
#include "StdAfx.h"
#include "WorkThread.h"
#include <process.h>

/////////////////////////////////////////////////////////////////////////////////////////////
// Public
/////////////////////////////////////////////////////////////////////////////////////////////

CWorkThread::CWorkThread(bool bCoInitialize)
	: m_csList{ 0 }
{
	m_bTerminate.store(false, std::memory_order_relaxed);
	m_bCoInitialize = bCoInitialize;
	::InitializeCriticalSection(&m_csList);
	// Auto-reset event avoids lost-wakeup races between SetEvent and WaitForSingleObject
	m_wakeUp = ::CreateEvent(0, FALSE, FALSE, NULL);

	// Use _beginthreadex so m_hThread remains valid until explicitly joined and closed with CloseHandle
	m_hThread = (HANDLE)_beginthreadex(NULL, 0, ThreadFunc, this, 0, NULL);
}

CWorkThread::~CWorkThread(void) {
	// Always ensure the worker thread has exited before tearing down m_csList and request queue
	Terminate();
	::EnterCriticalSection(&m_csList);
	for (std::list<CRequestBase*>::iterator iter = m_requestList.begin(); iter != m_requestList.end(); ++iter) {
		delete *iter;
	}
	m_requestList.clear();
	::LeaveCriticalSection(&m_csList);
	::DeleteCriticalSection(&m_csList);
	if (m_wakeUp != NULL) {
		::CloseHandle(m_wakeUp);
		m_wakeUp = NULL;
	}
}

void CWorkThread::RequestTerminate() {
	m_bTerminate.store(true, std::memory_order_release);
	if (m_wakeUp != NULL) {
		::SetEvent(m_wakeUp);
	}
}

void CWorkThread::ProcessAndWait(CRequestBase* pRequest) {
	if (pRequest == NULL) {
		return;
	}
	if (m_bTerminate.load(std::memory_order_acquire) || m_hThread == NULL) {
		delete pRequest;
		return;
	}
	bool bCreateEvent = pRequest->EventFinished == NULL;
	if (bCreateEvent) {
		pRequest->EventFinished = ::CreateEvent(0, TRUE, FALSE, NULL);
	}

	ProcessAsync(pRequest);
	::WaitForSingleObject(pRequest->EventFinished, INFINITE);

	if (bCreateEvent) {
		::CloseHandle(pRequest->EventFinished);
	}
	pRequest->Deleted.store(true, std::memory_order_release); // make sure the request is removed from the queue
}

void CWorkThread::ProcessAsync(CRequestBase* pRequest) {
	::EnterCriticalSection(&m_csList);
	m_requestList.push_back(pRequest);
	::LeaveCriticalSection(&m_csList);

	// there is something to process now
	::SetEvent(m_wakeUp);
}

void CWorkThread::Terminate() {
	RequestTerminate();
	if (m_hThread != NULL) {
		// Wait unconditionally so the derived object and static decoder caches are never destroyed under an active worker
		::WaitForSingleObject(m_hThread, INFINITE);
		::CloseHandle(m_hThread);
		m_hThread = NULL;
	}
}

void CWorkThread::Abort() {
	try {
		RequestTerminate();
		if (m_hThread != NULL) {
			if (WAIT_TIMEOUT == ::WaitForSingleObject(m_hThread, 100)) {
				::TerminateThread(m_hThread, 1);
				::WaitForSingleObject(m_hThread, 100);
			}
			::CloseHandle(m_hThread);
			m_hThread = NULL;
		}
	} catch (...) {
		// do not crash
	}
}

/////////////////////////////////////////////////////////////////////////////////////////////
// Private
/////////////////////////////////////////////////////////////////////////////////////////////

unsigned __stdcall CWorkThread::ThreadFunc(void* arg) {

	CWorkThread* thisPtr = (CWorkThread*) arg;
	if (thisPtr->m_bCoInitialize) {
		::CoInitialize(NULL);
	}
	do {
		::EnterCriticalSection(&thisPtr->m_csList);

		// Delete the requests marked for deletion from request queue
		DeleteAllRequestsMarkedForDeletion(thisPtr);

		// search a request that is not yet processed (stop dispatching once termination is requested)
		CRequestBase* requestHandled = NULL;
		int nNumUnprocessedRequests = 0;
		if (!thisPtr->m_bTerminate.load(std::memory_order_acquire)) {
			std::list<CRequestBase*>::iterator iter;
			for (iter = thisPtr->m_requestList.begin(); iter != thisPtr->m_requestList.end(); iter++) {
				if (!(*iter)->Processed.load(std::memory_order_acquire) && !(*iter)->Deleted.load(std::memory_order_acquire)) {
					requestHandled = *iter;
					nNumUnprocessedRequests++;
				}
			}
		}

		::LeaveCriticalSection(&thisPtr->m_csList);

		// process this request
		if (requestHandled != NULL && !thisPtr->m_bTerminate.load(std::memory_order_acquire)) {
			thisPtr->ProcessRequest(*requestHandled);
			requestHandled->Processed.store(true, std::memory_order_release);

			// Run AfterFinishProcess BEFORE signaling EventFinished so callers waking on the event
			// can safely mark Deleted = true or destroy the owner without racing requestHandled access.
			if (!thisPtr->m_bTerminate.load(std::memory_order_acquire)) {
				thisPtr->AfterFinishProcess(*requestHandled);
			}

			// Snapshot signaling fields before waking the caller; do not touch requestHandled afterwards.
			HANDLE hEventFinished = requestHandled->EventFinished;
			volatile LONG* pCounter = requestHandled->EventFinishedCounter;
			if (hEventFinished != NULL) {
				if (pCounter == NULL) {
					::SetEvent(hEventFinished);
				} else {
					LONG nNewValue = ::InterlockedDecrement(pCounter);
					if (nNewValue <= 0) {
						::SetEvent(hEventFinished);
					}
				}
			}
			nNumUnprocessedRequests--;
		}

		// if there are no more requests, sleep until woken up (auto-reset event)
		if (nNumUnprocessedRequests == 0 && !thisPtr->m_bTerminate.load(std::memory_order_acquire)) {
			::WaitForSingleObject(thisPtr->m_wakeUp, INFINITE);
		}
	} while (!thisPtr->m_bTerminate.load(std::memory_order_acquire));
	if (thisPtr->m_bCoInitialize) {
		::CoUninitialize();
	}
	return 0;
}

void CWorkThread::DeleteAllRequestsMarkedForDeletion(CWorkThread* thisPtr) {
	std::list<CRequestBase*>::iterator iter = thisPtr->m_requestList.begin();
	while (iter != thisPtr->m_requestList.end()) {
		if ((*iter)->Deleted.load(std::memory_order_acquire)) {
			delete *iter;
			iter = thisPtr->m_requestList.erase(iter);
		} else {
			++iter;
		}
	}
}
