#include "StdAfx.h"
#include "ProcessingThreadPool.h"
#include "SettingsProvider.h"

CProcessingThreadPool* CProcessingThreadPool::sm_instance;

///////////////////////////////////////////////////////////////////////////////////
// Supporting classes
///////////////////////////////////////////////////////////////////////////////////

// A request wrapping another request and adding information about the image strip to process.
class CWrappedRequest : public CRequestBase {
public:
	// nOffset, nSize defines the strip to process: 'nSize' rows, starting at row 'nOffset'
	CWrappedRequest(CProcessingRequest * pRequest, int nOffset, int nSize, HANDLE hEventFinished) : CRequestBase(hEventFinished) {
		InnerRequest = pRequest;
		Offset = nOffset;
		SizeY = nSize;
	}

	CProcessingRequest* InnerRequest;
	int Offset;
	int SizeY;
};


// Worker thread in thread pool, executing image processing operations on image strips
class CProcessingThread : public CWorkThread {
public:
	CProcessingThread(void) : CWorkThread(false) {}
	~CProcessingThread(void) {}

	// Start a processing request on this thread asynchronously, returns immediately
	void StartProcess(CWrappedRequest* pRequest);

	// Processes a request synchronously on the calling thread
	static void DoProcess(CProcessingRequest* pRequest, int nOffsetY, int nSizeY);
private:

	virtual void ProcessRequest(CRequestBase& request);
};

///////////////////////////////////////////////////////////////////////////////////
// CProcessingThreadPool
///////////////////////////////////////////////////////////////////////////////////

CProcessingThreadPool& CProcessingThreadPool::This() {
	if (sm_instance == NULL) {
		sm_instance = new CProcessingThreadPool();
	}
	return *sm_instance;
}

void CProcessingThreadPool::CreateThreadPoolThreads() {
	::EnterCriticalSection(&m_csPool);
	if (m_threads != NULL || m_nNumThreads > 0) {
		::LeaveCriticalSection(&m_csPool);
		return;
	}
	m_nNumThreads = CSettingsProvider::This().NumberOfCoresToUse() - 1;
	if (m_nNumThreads > 0) {
		m_threads = new CProcessingThread*[m_nNumThreads];
		for (int i = 0; i < m_nNumThreads; i++) {
			m_threads[i] = new CProcessingThread();
		}
	} else {
		m_threads = NULL;
	}
	::LeaveCriticalSection(&m_csPool);
}

void CProcessingThreadPool::StopAllThreads() {
	// Detach thread array under lock so concurrent Process() calls immediately fall back to the calling thread
	::EnterCriticalSection(&m_csPool);
	CProcessingThread** pThreads = m_threads;
	int nCount = m_nNumThreads;
	m_threads = NULL;
	m_nNumThreads = 0;
	::LeaveCriticalSection(&m_csPool);

	if (pThreads != NULL) {
		for (int i = 0; i < nCount; i++) {
			pThreads[i]->RequestTerminate();
		}
		for (int i = 0; i < nCount; i++) {
			pThreads[i]->Terminate();
			delete pThreads[i];
		}
		delete[] pThreads;
	}
}

bool CProcessingThreadPool::Process(CProcessingRequest* pRequest) {
	int nTargetCX = pRequest->ClippedTargetSize.cx;
	int nTargetCY = pRequest->ClippedTargetSize.cy;
	if ((long long)nTargetCX * nTargetCY < 100000 || nTargetCY <= 12) {
		CProcessingThread::DoProcess(pRequest, 0, nTargetCY);
		return pRequest->Success;
	}

	// Lock invariant: only one caller owns the shared worker threads at a time.
	// If another caller is already using the pool or shutdown is in progress, run on the calling thread directly.
	if (!::TryEnterCriticalSection(&m_csPool)) {
		CProcessingThread::DoProcess(pRequest, 0, nTargetCY);
		return pRequest->Success;
	}

	if (m_nNumThreads <= 0 || m_threads == NULL) {
		::LeaveCriticalSection(&m_csPool);
		CProcessingThread::DoProcess(pRequest, 0, nTargetCY);
		return pRequest->Success;
	}

	// Important: All slices must have a height dividable by 'StripPadding', except the last one
	int nNumThreadsUsed = m_nNumThreads + 1; // we also use the calling thread, thus +1
	int nSliceCY = 0;
	while (nNumThreadsUsed > 1 && (nSliceCY = ~(pRequest->StripPadding - 1) & (nTargetCY / nNumThreadsUsed)) < pRequest->StripPadding) {
		nNumThreadsUsed--;
	}
	// Run on calling thread only when nNumThreadsUsed shrinks to 1
	if (nNumThreadsUsed <= 1) {
		::LeaveCriticalSection(&m_csPool);
		CProcessingThread::DoProcess(pRequest, 0, nTargetCY);
		return pRequest->Success;
	}

	HANDLE eventFinished = ::CreateEvent(0, TRUE, FALSE, NULL);
	if (eventFinished == NULL) {
		::LeaveCriticalSection(&m_csPool);
		CProcessingThread::DoProcess(pRequest, 0, nTargetCY);
		return pRequest->Success;
	}

	int nLastCY = nTargetCY - (nNumThreadsUsed - 1) * nSliceCY;
	volatile LONG nRequestThreadCounter = nNumThreadsUsed - 1;
	int nCurrCY = 0;
	CWrappedRequest** pAllWrappedRequests = new CWrappedRequest*[nNumThreadsUsed - 1];
	for (int i = 0; i < nNumThreadsUsed - 1; i++) {
		pAllWrappedRequests[i] = new CWrappedRequest(pRequest, nCurrCY, nSliceCY, eventFinished);
		pAllWrappedRequests[i]->EventFinishedCounter = &nRequestThreadCounter;
		m_threads[i]->StartProcess(pAllWrappedRequests[i]);
		nCurrCY += nSliceCY;
	}
	CProcessingThread::DoProcess(pRequest, nCurrCY, nLastCY);
	::WaitForSingleObject(eventFinished, INFINITE);
	::CloseHandle(eventFinished);
	for (int i = 0; i < nNumThreadsUsed - 1; i++) {
		pAllWrappedRequests[i]->Deleted.store(true, std::memory_order_release); // thread pool threads will remove the requests from the queue
	}
	delete[] pAllWrappedRequests;
	::LeaveCriticalSection(&m_csPool);
	return pRequest->Success;
}

CProcessingThreadPool::CProcessingThreadPool(void)
	: m_csPool{ 0 } {
	::InitializeCriticalSection(&m_csPool);
	m_threads = NULL;
	m_nNumThreads = 0;
}


void CProcessingThread::StartProcess(CWrappedRequest* pRequest) {
	ProcessAsync(pRequest);
}

void CProcessingThread::DoProcess(CProcessingRequest* pRequest, int nOffsetY, int nSizeY) {
	// Processing is done in strips to reduce memory consumption and increase cache hit rate.
	// The following constant gives the number of pixels to process per strip.
	const uint32 MAX_SRC_PIXELS_PER_STRIP = 1024 * 100;
	uint32 nNumberOfPixelsInSource = (uint32)((pRequest->SourceSize.cx * (double)pRequest->ClippedTargetSize.cx / pRequest->FullTargetSize.cx) *
		(pRequest->SourceSize.cy * (double)nSizeY / pRequest->FullTargetSize.cy));
	uint32 nStrips = 1 + nNumberOfPixelsInSource / MAX_SRC_PIXELS_PER_STRIP;
	uint32 nStripHeight = nSizeY / nStrips;
	uint32 minimalStripHeight = min(16, pRequest->StripPadding);

	if (nStrips > 1) {
		nStripHeight = nStripHeight & ~(pRequest->StripPadding - 1); // must be dividable by 'StripPadding', except last strip
		nStripHeight = min(nSizeY, max(nStripHeight, minimalStripHeight));
	}
	int nSizeProcessed = 0;
	int nCurrentSizeY = nStripHeight;
	while (nSizeProcessed < nSizeY) {
		int nCurrentOffsetY = nOffsetY + nSizeProcessed;
		if (!pRequest->ProcessStrip(nCurrentOffsetY, nCurrentSizeY)) {
			pRequest->Success = false;
			break;
		}
		nSizeProcessed += nCurrentSizeY;
		nCurrentSizeY = min(nStripHeight, nSizeY - nSizeProcessed);
	}
}

void CProcessingThread::ProcessRequest(CRequestBase& request) {
	CWrappedRequest* pWrappedRequest = (CWrappedRequest*)&request;
	try {
		DoProcess(pWrappedRequest->InnerRequest, pWrappedRequest->Offset, pWrappedRequest->SizeY);
	}
	catch (...) {
		// Record failure on exception; base class guarantees EventFinished is signaled (例外時は失敗記録・シグナルは基底クラス担保)
		pWrappedRequest->InnerRequest->Success = false;
	}
}

