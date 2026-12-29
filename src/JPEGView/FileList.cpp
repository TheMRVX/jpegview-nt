#include "StdAfx.h"
#include "FileList.h"
#include "SettingsProvider.h"
#include "Helpers.h"
#include "DirectoryWatcher.h"
#include "MessageDef.h"
#include "Shlwapi.h"
#include <cwctype>
#include <process.h>
#include <random>
#include <vector>

///////////////////////////////////////////////////////////////////////////////////
// Helpers
///////////////////////////////////////////////////////////////////////////////////

// static initializers
Helpers::ESorting CFileDesc::sm_eSorting = Helpers::FS_LastModTime;
bool CFileDesc::sm_bSortAscending = true;
Helpers::ENavigationMode CFileList::sm_eMode = Helpers::NM_LoopDirectory;

static std::atomic<UINT_PTR> s_nextScanToken{ 0 };

// Helper to compute title offset inside a full path (supports both \ and /)
static int GetTitleOffset(const CString& sName) {
	return max(sName.ReverseFind(_T('\\')), sName.ReverseFind(_T('/'))) + 1;
}

// Helper to add the current file of filefind object to the list
static void AddToFileList(std::list<CFileDesc> & fileList, Helpers::CLongFindFile & fileFind, LPCTSTR expectedExtension) {
	if (!fileFind.IsDirectory()) {
		if (expectedExtension != NULL) {
			// compare if the extension is the expected extension
			// this is required because a strange behavior of CFindFile: If searching for "*.tif", .tiff files are also found
			CString fileName = fileFind.GetFileName();
			int lastDot = fileName.ReverseFind(_T('.'));
			if (lastDot < 0 || _tcsicmp(((LPCTSTR)fileName) + lastDot + 1, expectedExtension) != 0) {
				return;
			}
		}
		FILETIME lastWriteTime, creationTime;
		fileFind.GetLastWriteTime(&lastWriteTime);
		fileFind.GetCreationTime(&creationTime);
		fileList.emplace_back(fileFind.GetFilePath(), &lastWriteTime, &creationTime, fileFind.GetFileSize());
	}
}

// Used by method below
static bool IsNoLogicalStrCmpSetInRegistryHive(HKEY hKeyRoot) {
	HKEY key;
	if (RegOpenKeyEx(hKeyRoot, _T("Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer"), 0, KEY_READ, &key) == ERROR_SUCCESS) {
		DWORD value;
		DWORD size = sizeof(DWORD);
		DWORD type;
		if (RegQueryValueEx(key, _T("NoStrCmpLogical"), NULL, &type, (LPBYTE)&value, &size) == ERROR_SUCCESS) {
			if (type == REG_DWORD) {
				RegCloseKey(key);
				return value == 1;
			}
		}
		RegCloseKey(key);
	}
	return false;
}

// Queries the registry if logical string comparing (file9.txt before file10.txt) shall be used.
// Thread-safe C++11 function-local static initialization.
static bool UseLogicalStringCompare() {
	static const bool s_bUseLogicalStringCompare =
		!(IsNoLogicalStrCmpSetInRegistryHive(HKEY_LOCAL_MACHINE) ||
		  IsNoLogicalStrCmpSetInRegistryHive(HKEY_CURRENT_USER));
	return s_bUseLogicalStringCompare;
}

static int CompareDirNames(const CString& a, const CString& b) {
	if (UseLogicalStringCompare()) {
		return StrCmpLogicalW(a, b);
	}
	return _tcsicoll(a, b);
}

static std::wstring ToLowerWString(LPCTSTR szText) {
	std::wstring result;
	if (szText == NULL) {
		return result;
	}
	size_t nLen = _tcslen(szText);
	result.reserve(nLen);
	for (size_t i = 0; i < nLen; i++) {
		result.push_back((wchar_t)std::towlower(szText[i]));
	}
	return result;
}

static std::wstring NormalizeDirKey(const CString& sDir) {
	CString sInput = sDir;
	if (sInput.GetLength() == 2 && sInput[1] == _T(':')) {
		sInput += _T('\\');
	}
	CString sFull = Helpers::GetFullPathNameLong(sInput);
	sFull.Replace(_T('/'), _T('\\'));
	while (sFull.GetLength() > 3 && sFull[sFull.GetLength() - 1] == _T('\\')) {
		sFull = sFull.Left(sFull.GetLength() - 1);
	}
	return ToLowerWString(sFull);
}

///////////////////////////////////////////////////////////////////////////////////
// CFileDesc
///////////////////////////////////////////////////////////////////////////////////

CFileDesc::CFileDesc(const CString & sName, const FILETIME* lastModTime, const FILETIME* creationTime, __int64 fileSize)
	: CFileDesc(sName, lastModTime, creationTime, fileSize, rand()) {
}

CFileDesc::CFileDesc(const CString & sName, const FILETIME* lastModTime, const FILETIME* creationTime, __int64 fileSize, int nRandomOrderNumber) {
	m_sName = sName;
	m_nTitleOffset = GetTitleOffset(m_sName);
	memcpy(&m_lastModTime, lastModTime, sizeof(FILETIME));
	memcpy(&m_creationTime, creationTime, sizeof(FILETIME));
	m_nRandomOrderNumber = nRandomOrderNumber;
	m_fileSize = fileSize;
}

bool CFileDesc::LessThan(const CFileDesc& other, Helpers::ESorting eSorting, bool bAscending) const {
	bool bLess = false;
	if (eSorting == Helpers::FS_CreationTime || eSorting == Helpers::FS_LastModTime) {
		const FILETIME* pTime = (eSorting == Helpers::FS_LastModTime) ? &m_lastModTime : &m_creationTime;
		const FILETIME* pTimeOther = (eSorting == Helpers::FS_LastModTime) ? &(other.m_lastModTime) : &(other.m_creationTime);
		if (pTime->dwHighDateTime < pTimeOther->dwHighDateTime) {
			bLess = true;
		} else if (pTime->dwHighDateTime > pTimeOther->dwHighDateTime) {
			bLess = false;
		} else {
			bLess = pTime->dwLowDateTime < pTimeOther->dwLowDateTime;
		}
	} else if (eSorting == Helpers::FS_Random) {
		bLess = m_nRandomOrderNumber < other.m_nRandomOrderNumber;
	} else if (eSorting == Helpers::FS_FileSize) {
		bLess = m_fileSize < other.m_fileSize;
	} else {
		bLess = CompareDirNames(GetTitle(), other.GetTitle()) < 0;
	}
	return bAscending ? bLess : !bLess;
}

bool CFileDesc::SortAscending(const CFileDesc& other) const {
	return LessThan(other, sm_eSorting, true);
}

bool CFileDesc::operator < (const CFileDesc& other) const {
	return LessThan(other, sm_eSorting, sm_bSortAscending);
}

void CFileDesc::SetName(LPCTSTR sNewName) {
	m_sName = sNewName;
	m_nTitleOffset = GetTitleOffset(m_sName);
}

void CFileDesc::SetModificationDate(const FILETIME& lastModDate) {
	memcpy(&m_lastModTime, &lastModDate, sizeof(FILETIME));
}

///////////////////////////////////////////////////////////////////////////////////
// Public interface
///////////////////////////////////////////////////////////////////////////////////

// image file types supported internally (there are additional endings for RAW and WIC - these come from INI file)
// NOTE: when adding more supported filetypes, update installer to add another extension for "SupportedTypes"
static const int cnNumEndingsInternal = 24;
static const TCHAR* csFileEndingsInternal[cnNumEndingsInternal] = {_T("jpg"), _T("jpeg"), _T("jfif"), _T("bmp"), _T("png"),
	_T("tif"), _T("tiff"), _T("gif"), _T("webp"), _T("jxl"), _T("avif"), _T("heif"), _T("heic"), _T("hif"), _T("tga"), _T("qoi"), _T("psd"), _T("psb"), _T("svg"), _T("svgz"),
	_T("ico"), _T("wmf"), _T("emf"), _T("dds") };
// supported camera RAW formats (aligned with JPEGView.ini defaults)
static const TCHAR* csFileEndingsRAW = _T("*.pef;*.dng;*.crw;*.nef;*.cr2;*.mrw;*.rw2;*.orf;*.x3f;*.arw;*.kdc;*.nrw;*.dcr;*.sr2;*.raf;*.rwl;*.srw;*.3fr;*.iiq;*.gpr;*.cr3;*.erf;*.mos");

struct CSupportedEndings {
	std::unordered_set<std::wstring> set;
	std::vector<std::wstring> ordered;
};

__declspec(dllimport) bool __stdcall WICPresent(void);

// Check if Windows Image Codecs library is present
static bool WICPresentGuarded(void) {
	try {
		return WICPresent();
	} catch (...) {
		return false;
	}
}

static void AddNormalizedEnding(CSupportedEndings& out, const std::wstring& raw) {
	size_t start = 0;
	size_t end = raw.size();
	while (start < end && std::iswspace(raw[start])) start++;
	while (end > start && std::iswspace(raw[end - 1])) end--;
	while (start < end && (raw[start] == L'*' || raw[start] == L'.')) start++;
	if (start >= end) {
		return;
	}
	std::wstring normalized;
	normalized.reserve(end - start);
	for (size_t i = start; i < end; i++) {
		normalized.push_back((wchar_t)std::towlower(raw[i]));
	}
	if (out.set.insert(normalized).second) {
		out.ordered.push_back(normalized);
	}
}

// Parses a semicolon separated list of file endings of the form "*.nef;*.cr2;*.dng"
static void ParseAndAddFileEndings(CSupportedEndings& out, LPCTSTR sEndings) {
	if (sEndings == NULL) {
		return;
	}
	std::wstring input(sEndings);
	size_t pos = 0;
	while (pos < input.size()) {
		size_t semi = input.find(L';', pos);
		size_t len = (semi == std::wstring::npos) ? (input.size() - pos) : (semi - pos);
		AddNormalizedEnding(out, input.substr(pos, len));
		if (semi == std::wstring::npos) {
			break;
		}
		pos = semi + 1;
	}
}

// Gets all deduplicated supported file endings (must be first called on UI thread before worker scans)
static CSupportedEndings& GetSupportedEndings() {
	static CSupportedEndings s_endings;
	static bool s_bInitialized = false;
	if (!s_bInitialized) {
		s_bInitialized = true;
		for (int i = 0; i < cnNumEndingsInternal; i++) {
			AddNormalizedEnding(s_endings, csFileEndingsInternal[i]);
		}
		LPCTSTR sFileEndingsWIC = CSettingsProvider::This().FilesProcessedByWIC();
		if (sFileEndingsWIC != NULL && _tcslen(sFileEndingsWIC) > 2 && WICPresentGuarded()) {
			ParseAndAddFileEndings(s_endings, sFileEndingsWIC);
		}
		ParseAndAddFileEndings(s_endings, CSettingsProvider::This().FileEndingsRAW());
	}
	return s_endings;
}

static bool IsSupportedEnding(const std::unordered_set<std::wstring>& endings, const CString& sEndingLower) {
	return endings.find(std::wstring((LPCTSTR)sEndingLower)) != endings.end();
}

// Collects all supported image files in sDirectory using a single directory pass.
// Does not touch CFileList state or mutable statics - safe to run on a worker thread.
static void CollectImageFiles(
	const CString& sDirectory,
	const std::unordered_set<std::wstring>& endings,
	Helpers::ESorting eSorting,
	bool bSortAscending,
	const std::atomic<bool>* pAbort,
	std::list<CFileDesc>& outList) {

	outList.clear();
	if (sDirectory.IsEmpty()) {
		return;
	}

	std::mt19937 rng((unsigned int)::GetTickCount() ^ (unsigned int)::GetCurrentThreadId());
	std::uniform_int_distribution<int> dist(0, INT_MAX);
	Helpers::CLongFindFile fileFind;
	unsigned int nScanned = 0;

	if (fileFind.FindFile(sDirectory + _T("\\*"))) {
		do {
			if ((++nScanned & 255) == 0 && pAbort != NULL && pAbort->load(std::memory_order_relaxed)) {
				outList.clear();
				return;
			}
			if (fileFind.IsDirectory()) {
				continue;
			}
			CString fileName = fileFind.GetFileName();
			int lastDot = fileName.ReverseFind(_T('.'));
			if (lastDot < 0) {
				continue;
			}
			std::wstring sExt = ToLowerWString(((LPCTSTR)fileName) + lastDot + 1);
			if (endings.find(sExt) == endings.end()) {
				continue;
			}
			FILETIME lastWriteTime, creationTime;
			fileFind.GetLastWriteTime(&lastWriteTime);
			fileFind.GetCreationTime(&creationTime);
			outList.emplace_back(fileFind.GetFilePath(), &lastWriteTime, &creationTime, fileFind.GetFileSize(), dist(rng));
		} while (fileFind.FindNextFile());
	}

	if (pAbort != NULL && pAbort->load(std::memory_order_relaxed)) {
		outList.clear();
		return;
	}

	outList.sort([eSorting, bSortAscending](const CFileDesc& a, const CFileDesc& b) {
		return a.LessThan(b, eSorting, bSortAscending);
	});
}

struct CFileList::AsyncScanContext {
	CString sDirectory;
	std::unordered_set<std::wstring> supportedEndings;
	Helpers::ESorting eSorting;
	bool bSortAscending;
	std::atomic<bool> bAbort{ false };
	std::list<CFileDesc> resultList;
	bool bCompleted{ false };
	HWND hNotifyWnd{ NULL };
	UINT_PTR nScanToken{ 0 };
	HANDLE hScanDone{ NULL };
};

CFileList::CFileList(const CString & sInitialFile, CDirectoryWatcher & directoryWatcher, 
	Helpers::ESorting eInitialSorting, bool isSortedAscending, bool bWrapAroundFolder,
	int nLevel, bool forceSorting, bool bUpdateDirectoryWatcher, HWND hNotifyWnd)
	: m_directoryWatcher(directoryWatcher) {

	CFileDesc::SetSorting(eInitialSorting, isSortedAscending);
	m_bDeleteHistory = true;
	m_bWrapAroundFolder = bWrapAroundFolder;
	CString sNormalized = sInitialFile;
	sNormalized.Replace(_T('/'), _T('\\'));
	DWORD dwAttrs = ::GetFileAttributes(sNormalized);
	bool bIsDirectory = (dwAttrs != INVALID_FILE_ATTRIBUTES) && ((dwAttrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
	if (bIsDirectory && !sNormalized.IsEmpty() && sNormalized[sNormalized.GetLength() - 1] != _T('\\')) {
		sNormalized += _T('\\');
	}
	while (sNormalized.GetLength() > 3 && sNormalized[sNormalized.GetLength() - 1] == _T('\\') && sNormalized[sNormalized.GetLength() - 2] == _T('\\')) {
		sNormalized = sNormalized.Left(sNormalized.GetLength() - 1);
	}
	m_sInitialFile = sNormalized;
	m_nLevel = nLevel;
	m_next = m_prev = NULL;
	m_bCheckPointValid = false;
	m_hScanThread = NULL;
	m_hScanDone = ::CreateEvent(NULL, TRUE, TRUE, NULL);
	m_pScanContext = NULL;
	m_nScanToken = 0;
	m_hNotifyWnd = hNotifyWnd;

	int nPos = sNormalized.ReverseFind(_T('\\'));
	m_sDirectory = (nPos > 0) ? sNormalized.Left(nPos) : _T(""); // the backslash is stripped away!
	nPos = sNormalized.ReverseFind(_T('.'));
	CString sExtensionInitialFile = (nPos > 0) ? sNormalized.Right(sNormalized.GetLength()-nPos-1) : _T("");
	sExtensionInitialFile.MakeLower();

	// Ensure supported extension registry (including delay-loaded WICPresent) is initialized on UI thread
	CSupportedEndings& endings = GetSupportedEndings();
	bool bImageFile = !bIsDirectory && IsImageFile(sExtensionInitialFile);
	if (!bIsDirectory && !bImageFile && !sExtensionInitialFile.IsEmpty() && _tcsstr(csFileEndingsRAW, _T("*.") + sExtensionInitialFile) != NULL) {
		// initial file is a supported camera raw file but was excluded in INI file - add temporarily to file ending list
		AddNormalizedEnding(endings, (LPCTSTR)sExtensionInitialFile);
		CSettingsProvider::This().AddTemporaryRAWFileEnding(sExtensionInitialFile);
		bImageFile = true;
	}
	m_bIsSlideShowList = !bIsDirectory && !bImageFile && TryReadingSlideShowList(sNormalized);
	m_nMarkedIndexShow = -1;

	if (bUpdateDirectoryWatcher) {
		m_directoryWatcher.SetCurrentDirectory(m_sDirectory);
	}

	if (!m_bIsSlideShowList) {
		bool bSeededAsync = false;
		if (bImageFile && m_hNotifyWnd != NULL) {
			// Fast path: seed with the opened file so frame 1 displays immediately,
			// then enumerate the remaining folder contents on a worker thread.
			Helpers::CLongFindFile fileFind;
			if (fileFind.FindFile(sNormalized) && !fileFind.IsDirectory()) {
				AddToFileList(m_fileList, fileFind, NULL);
				m_iter = m_iterStart = m_fileList.begin();
				CString sSeedName = (m_iter != m_fileList.end()) ? m_iter->GetName() : sNormalized;
				StartAsyncScan(sSeedName);
				bSeededAsync = true;
			}
		}
		if (bSeededAsync) {
			// already seeded and scanning asynchronously
		} else if (bImageFile || bIsDirectory) {
			FindFiles();
			m_iter = FindFile(sNormalized);
			m_iterStart = bWrapAroundFolder ? m_iter : m_fileList.begin();
		} else {
			// neither image file nor directory nor list of file names - try to read anyway but normally will fail
			Helpers::CLongFindFile fileFind;
			if (fileFind.FindFile(sNormalized)) {
				AddToFileList(m_fileList, fileFind, NULL);
			}
			m_iter = m_iterStart = m_fileList.begin();
		}
	} else {
		sm_eMode = Helpers::NM_LoopDirectory;
		if (forceSorting) m_fileList.sort();
		m_iter = m_iterStart = m_fileList.begin();
	}
}

CFileList::~CFileList() {
	AbortAsyncScan();
	if (m_hScanDone != NULL) {
		::CloseHandle(m_hScanDone);
		m_hScanDone = NULL;
	}
	if (m_bDeleteHistory) {
		DeleteHistory();
	}
	m_fileList.clear();
}

CString CFileList::GetSupportedFileEndings() {
	const CSupportedEndings& endings = GetSupportedEndings();
	CString sList;
	for (size_t i = 0; i < endings.ordered.size(); i++) {
		sList += _T("*.");
		sList += endings.ordered[i].c_str();
		if (i + 1 < endings.ordered.size()) sList += _T(";");
	}
	return sList;
}

void CFileList::Reload(LPCTSTR sFileName, bool clearForwardHistory) {
	LPCTSTR sCurrent = sFileName;
	if (sCurrent == NULL) {
		sCurrent = Current();
		if (sCurrent == NULL) {
			AbortAsyncScan();
			m_fileList.clear();
			m_iter = m_iterStart = m_fileList.end();
			return;
		}
	}

	CString sCurrentFile = sCurrent;

	if (clearForwardHistory) {
		// delete the chain of CFileLists forward
		CFileList* pFileList = this->m_next;
		while (pFileList != NULL && pFileList->m_prev != NULL) {
			CFileList* thisList = pFileList;
			pFileList = pFileList->m_next;
			thisList->m_bDeleteHistory = false;
			delete thisList;
		}
		m_next = NULL;
	}

	if (!m_bIsSlideShowList) {
		// Abort any obsolete async scan immediately rather than waiting to discard its result
		AbortAsyncScan();
		FindFiles();
		m_iterStart = m_bWrapAroundFolder ? FindFile(m_sInitialFile) : m_fileList.begin();
	} else {
		VerifyFiles(); // maybe some of the files got deleted or moved
		m_iterStart = m_fileList.begin();
	}
	m_iter = FindFile(sCurrentFile); // go again to current file
}

bool CFileList::CurrentFileExists() const {
	if (Current() != NULL) {
		return ::GetFileAttributes(Current()) != INVALID_FILE_ATTRIBUTES;
	}
	return false;
}

bool CFileList::DriveHasRecycleBin(LPCTSTR filePath) {
	TCHAR driveLetter[3];
	if (_tcslen(filePath) < 3) return false;
	driveLetter[0] = filePath[0];
	driveLetter[1] = filePath[1];
	driveLetter[2] = 0;

	if (driveLetter[0] == _T('\\') && driveLetter[1] == _T('\\')) return false; // remote drive, no recycle bin

	CString recycleBin = CString((LPCTSTR(driveLetter))) + _T("\\$Recycle.Bin\\");

	DWORD attributes = ::GetFileAttributes(recycleBin);
	if (attributes == INVALID_FILE_ATTRIBUTES) return false;
	if (attributes & FILE_ATTRIBUTE_DIRECTORY) return true; // this is a directory!

	return false; // this is not a directory!
}

bool CFileList::DeleteFile(LPCTSTR fileNameWithPath) const {
	if (fileNameWithPath != NULL) {
		// Buffer-length invariant: SHFILEOPSTRUCT::pFrom requires a double-null-terminated string;
		// allocate nLen + 2 zero-initialized TCHARs so long paths cannot overflow the stack.
		size_t nLen = _tcslen(fileNameWithPath);
		std::vector<TCHAR> fileName(nLen + 2, 0);
		memcpy(fileName.data(), fileNameWithPath, nLen * sizeof(TCHAR));

		SHFILEOPSTRUCT fileOp{ 0 };
		fileOp.hwnd = NULL;
		fileOp.wFunc = FO_DELETE;
		fileOp.pFrom = fileName.data();
		fileOp.pTo = NULL;
		fileOp.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION;
		fileOp.hNameMappings = NULL;
		if (::SHFileOperation(&fileOp) == 0 && !fileOp.fAnyOperationsAborted) {
			return true;
		}
	}
	return false;
}

void CFileList::FileHasRenamed(LPCTSTR sOldFileName, LPCTSTR sNewFileName) {
	EnsureFileListReady();
	if (_tcsicmp(sOldFileName, m_sInitialFile) == 0) {
		m_sInitialFile = sNewFileName;
	}
	std::list<CFileDesc>::iterator iter;
	for (iter = m_fileList.begin( ); iter != m_fileList.end( ); iter++ ) {
		if (_tcsicmp(sOldFileName, iter->GetName()) == 0) {
			iter->SetName(sNewFileName);
		}
	}
}

void CFileList::ModificationTimeChanged() {
	EnsureFileListReady();
	if (m_iter != m_fileList.end()) {
		LPCTSTR sName = m_iter->GetName();
		HANDLE hFile = ::CreateFile(sName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
		if (hFile != INVALID_HANDLE_VALUE) {
			FILETIME lastModTime;
			if (::GetFileTime(hFile, NULL, NULL, &lastModTime)) {
				m_iter->SetModificationDate(lastModTime);
			}
			::CloseHandle(hFile);
		}
	}
}

CFileList* CFileList::Next() {
	EnsureFileListReady();
	m_nMarkedIndexShow = -1;
	if (m_fileList.size() > 0) {
		std::list<CFileDesc>::iterator iterTemp = m_iter;
		if (iterTemp == m_fileList.end())
			return this;
		iterTemp++;
		if (iterTemp == m_fileList.end()) {
			iterTemp = m_fileList.begin();
		}
		if (iterTemp == m_iterStart) {
			// we are finished with this folder
			if (sm_eMode == Helpers::NM_LoopDirectory) {
				if (!m_bWrapAroundFolder) {
					return this;
				}
			} else {
				CFileList* pNextList = WrapToNextImage();
				if (pNextList == NULL) {
					return m_bWrapAroundFolder ? GotoFirstShown() : this;
				}
				if (pNextList != this) {
					// leave current iterator on m_iterStart and return the new list
					return pNextList;
				}
			}
		}
		NextInFolder();
	} else {
		// current filelist is empty, try to go to another folder
		CFileList* pNextList = WrapToNextImage();
		if (pNextList != NULL) {
			return pNextList;
		}
	}
	return this;
}

CFileList* CFileList::Prev() {
	EnsureFileListReady();
	m_nMarkedIndexShow = -1;
	if (m_iter == m_iterStart) {
		if (sm_eMode == Helpers::NM_LoopDirectory) {
			if (!m_bWrapAroundFolder) {
				return this;
			}
			if (m_iter == m_fileList.begin()) {
				MoveIterToLast();
			} else {
				m_iter--;
			}
			return this;
		} else {
			return WrapToPrevImage();
		}
	}
	if (m_fileList.size() > 0) {
		if (m_iter == m_fileList.begin()) {
			m_iter = m_fileList.end();
			m_iter--;
		} else {
			m_iter--;
		}
	}
	return this;
}

void CFileList::First() {
	EnsureFileListReady();
	m_nMarkedIndexShow = -1;
	m_iter = m_iterStart = m_fileList.begin();
}

void CFileList::Last() {
	EnsureFileListReady();
	m_nMarkedIndexShow = -1;
	MoveIterToLast();
	m_iterStart = m_fileList.begin();
}

CFileList* CFileList::AwayFromCurrent() {
	EnsureFileListReady();
	LPCTSTR sCurrentFile = Current();
	LPCTSTR sNextFile = PeekNextPrev(1, true, false);
	if (sCurrentFile == NULL || sNextFile == NULL || _tcscmp(sCurrentFile, sNextFile) == 0) {
		CFileList* pFileList = Prev();
		if (Current() != NULL && sCurrentFile != NULL && _tcscmp(sCurrentFile, Current()) == 0) {
			// not moved away, only one image
			m_iter = m_fileList.end();
		}
		return pFileList;
	} else {
		return Next();
	}
}

LPCTSTR CFileList::Current() const {
	if (m_iter != m_fileList.end()) {
		return m_iter->GetName();
	} else {
		return NULL;
	}
}

LPCTSTR CFileList::CurrentFileTitle() const {
	LPCTSTR sCurrent = Current();
	if (sCurrent != NULL) {
		LPCTSTR sTitle = _tcsrchr(sCurrent, _T('\\'));
		if (sTitle == NULL) sTitle = sCurrent; else sTitle++;
		return sTitle;
	} else {
		return NULL;
	}
}

LPCTSTR CFileList::CurrentDirectory() const {
	if (m_sDirectory.GetLength() > 0) {
		return m_sDirectory;
	} else {
		return NULL;
	}
}

int CFileList::CurrentIndex() const {
	int i = 0;
	std::list<CFileDesc>::const_iterator iter;
	for (iter = m_fileList.begin( ); iter != m_fileList.end( ); iter++ ) {
		if (iter == m_iter) {
			return i;
		}
		i++;
	}
	return -1;
}

const FILETIME* CFileList::CurrentModificationTime() const {
	if (m_iter != m_fileList.end()) {
		return &(m_iter->GetLastModTime());
	} else {
		return NULL;
	}
}

LPCTSTR CFileList::PeekNextPrevInternal(int nIndex, bool bForward, std::vector<std::pair<CFileList*, std::list<CFileDesc>::iterator>>& saved) {
	saved.emplace_back(this, m_iter);
	if (nIndex != 0) {
		CFileList* pFL = bForward ? Next() : Prev();
		return pFL->PeekNextPrevInternal(nIndex - 1, bForward, saved);
	}
	return Current();
}

LPCTSTR CFileList::PeekNextPrev(int nIndex, bool bForward, bool bToggle) {
	EnsureFileListReady();
	if (bToggle) {
		return (m_nMarkedIndexShow == 0) ? m_sMarkedFile : m_sMarkedFileCurrent;
	}
	if (nIndex < 0) {
		return Current();
	}
	// Restore every visited node's iterator so multi-folder lookahead never mutates ancestors
	std::vector<std::pair<CFileList*, std::list<CFileDesc>::iterator>> saved;
	saved.reserve((size_t)nIndex + 1);
	LPCTSTR sFileName = PeekNextPrevInternal(nIndex, bForward, saved);
	for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
		it->first->m_iter = it->second;
	}
	return sFileName;
}

void CFileList::SetSorting(Helpers::ESorting eSorting, bool sortAscending) {
	EnsureFileListReady();
	if (eSorting != CFileDesc::GetSorting() || sortAscending != CFileDesc::IsSortedAscending()) {
		CString sThisFile = (m_iter != m_fileList.end()) ? m_iter->GetName() : "";
		CFileDesc::SetSorting(eSorting, sortAscending);
		m_fileList.sort();
		m_iter = FindFile(sThisFile);
		m_iterStart = m_bWrapAroundFolder ? m_iter : m_fileList.begin();
	}
}

Helpers::ESorting CFileList::GetSorting() const {
	return CFileDesc::GetSorting();
}

bool CFileList::IsSortedAscending() const {
	return CFileDesc::IsSortedAscending();
}

void CFileList::SetNavigationMode(Helpers::ENavigationMode eMode) {
	if (m_bIsSlideShowList || eMode == sm_eMode) {
		return;
	}

	sm_eMode = eMode;
	DeleteHistory();
	m_nLevel = 0;
	m_iterStart = m_bWrapAroundFolder ? m_iter : m_fileList.begin();
}

void CFileList::MarkCurrentFile() {
	LPCTSTR sCurrent = Current();
	if (::GetFileAttributes(sCurrent) != INVALID_FILE_ATTRIBUTES) {
		m_sMarkedFile = CString(sCurrent);
		m_sMarkedFileCurrent = _T("");
		m_nMarkedIndexShow = -1;
	}
}

bool CFileList::FileMarkedForToggle() {
	return !m_sMarkedFile.IsEmpty();
}

void CFileList::ToggleBetweenMarkedAndCurrentFile() {
	EnsureFileListReady();
	if (m_nMarkedIndexShow == -1) {
		m_nMarkedIndexShow = 0;
	}
	LPCTSTR sNewFile = (m_nMarkedIndexShow == 0) ? m_sMarkedFile : m_sMarkedFileCurrent;
	if (sNewFile[0] == 0) {
		return;
	}
	if (m_nMarkedIndexShow == 0) {
		m_sMarkedFileCurrent = Current();
	}

	AbortAsyncScan();
	m_sInitialFile = sNewFile;
	m_sInitialFile.Replace(_T('/'), _T('\\'));
	int nPos = m_sInitialFile.ReverseFind(_T('\\'));
	m_sDirectory = (nPos > 0) ? m_sInitialFile.Left(nPos) : _T(""); // the backslash is stripped away!

	DeleteHistory();
	Reload(m_sInitialFile);

	m_nMarkedIndexShow = (m_nMarkedIndexShow + 1) & 1;
}

void CFileList::SetCheckpoint() {
	if (m_iter != m_fileList.end()) {
		m_sCheckPointFile = m_iter->GetName();
		m_bCheckPointValid = true;
	} else {
		m_sCheckPointFile.Empty();
		m_bCheckPointValid = false;
	}
}

bool CFileList::ChangedSinceCheckpoint() const {
	if (!m_bCheckPointValid) {
		return m_iter != m_fileList.end();
	}
	if (m_iter == m_fileList.end()) {
		return true;
	}
	return _tcsicmp(m_sCheckPointFile, m_iter->GetName()) != 0;
}

bool CFileList::CanOpenCurrentFileForReading() const
{
	LPCTSTR sCurrentFile = Current();
	if (sCurrentFile != NULL && sCurrentFile[0] != 0) {
		HANDLE hFile = ::CreateFile(Current(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
		if (hFile != INVALID_HANDLE_VALUE) {
			::CloseHandle(hFile);
			return true;
		}
	}
	return false;
}

void CFileList::DeleteHistory(bool onlyForward) {
	// delete the chain of CFileLists forward and backward and only leave the current node alive
	CFileList* pFileList = this->m_next;
	while (pFileList != NULL && pFileList->m_prev != NULL) {
		CFileList* thisList = pFileList;
		pFileList = pFileList->m_next;
		thisList->m_bDeleteHistory = false; // prevent multiple delete
		delete thisList;
	}
	if (!onlyForward) {
		pFileList = this->m_prev;
		while (pFileList != NULL) {
			CFileList* thisList = pFileList;
			pFileList = pFileList->m_prev;
			thisList->m_bDeleteHistory = false;  // prevent multiple delete
			delete thisList;
		}
		m_prev = NULL;
	}
	m_next = NULL;
	
}

bool CFileList::IsFileListReady() const {
	return m_hScanThread == NULL && m_pScanContext == NULL;
}

void CFileList::EnsureFileListReady() {
	if (m_hScanThread != NULL) {
		::WaitForSingleObject(m_hScanThread, INFINITE);
		::CloseHandle(m_hScanThread);
		m_hScanThread = NULL;
	}
	ApplyScanResult();
}

bool CFileList::OnAsyncScanCompleted(UINT_PTR nScanToken) {
	if (nScanToken == 0 || nScanToken != m_nScanToken || m_pScanContext == NULL) {
		return false;
	}
	EnsureFileListReady();
	return true;
}

void CFileList::ActivateDirectoryWatcher() {
	m_directoryWatcher.SetCurrentDirectory(m_sDirectory);
}

void CFileList::DetachEmptyPredecessors() {
	CFileList* pPrev = m_prev;
	while (pPrev != NULL && pPrev->m_fileList.empty()) {
		CFileList* pToDelete = pPrev;
		pPrev = pPrev->m_prev;
		pToDelete->m_bDeleteHistory = false;
		delete pToDelete;
	}
	m_prev = pPrev;
	if (m_prev != NULL) {
		m_prev->m_next = this;
	}
}

///////////////////////////////////////////////////////////////////////////////////
// Private
///////////////////////////////////////////////////////////////////////////////////

void CFileList::StartAsyncScan(LPCTSTR sFileToRestore) {
	AbortAsyncScan();
	m_sFileToRestoreAfterScan = (sFileToRestore != NULL) ? sFileToRestore : _T("");
	AsyncScanContext* pCtx = new AsyncScanContext();
	pCtx->sDirectory = m_sDirectory;
	pCtx->supportedEndings = GetSupportedEndings().set;
	pCtx->eSorting = CFileDesc::GetSorting();
	pCtx->bSortAscending = CFileDesc::IsSortedAscending();
	pCtx->hNotifyWnd = m_hNotifyWnd;
	pCtx->nScanToken = s_nextScanToken.fetch_add(1, std::memory_order_relaxed) + 1;
	pCtx->hScanDone = m_hScanDone;

	m_pScanContext = pCtx;
	m_nScanToken = pCtx->nScanToken;
	::ResetEvent(m_hScanDone);

	unsigned int nThreadId = 0;
	m_hScanThread = (HANDLE)_beginthreadex(NULL, 0, ScanThreadProc, pCtx, 0, &nThreadId);
	if (m_hScanThread == NULL) {
		CollectImageFiles(pCtx->sDirectory, pCtx->supportedEndings, pCtx->eSorting, pCtx->bSortAscending, &pCtx->bAbort, pCtx->resultList);
		pCtx->bCompleted = !pCtx->bAbort.load(std::memory_order_relaxed);
		::SetEvent(m_hScanDone);
		ApplyScanResult();
	}
}

void CFileList::AbortAsyncScan() {
	if (m_pScanContext != NULL) {
		m_pScanContext->bAbort.store(true, std::memory_order_relaxed);
	}
	if (m_hScanThread != NULL) {
		::WaitForSingleObject(m_hScanThread, INFINITE);
		::CloseHandle(m_hScanThread);
		m_hScanThread = NULL;
	}
	delete m_pScanContext;
	m_pScanContext = NULL;
	m_nScanToken = 0;
	m_sFileToRestoreAfterScan.Empty();
	if (m_hScanDone != NULL) {
		::SetEvent(m_hScanDone);
	}
}

void CFileList::ApplyScanResult() {
	if (m_pScanContext == NULL) {
		return;
	}
	AsyncScanContext* pCtx = m_pScanContext;
	m_pScanContext = NULL;
	m_nScanToken = 0;

	if (pCtx->bCompleted) {
		CString sRestore = m_sFileToRestoreAfterScan;
		if (sRestore.IsEmpty() && m_iter != m_fileList.end()) {
			sRestore = m_iter->GetName();
		}
		m_fileList.swap(pCtx->resultList);
		if (pCtx->eSorting != CFileDesc::GetSorting() || pCtx->bSortAscending != CFileDesc::IsSortedAscending()) {
			m_fileList.sort();
		}
		m_iter = FindFile(sRestore);
		m_iterStart = m_bWrapAroundFolder ? m_iter : m_fileList.begin();
	}
	m_sFileToRestoreAfterScan.Empty();
	delete pCtx;
}

unsigned __stdcall CFileList::ScanThreadProc(void* pParam) {
	AsyncScanContext* pCtx = (AsyncScanContext*)pParam;
	CollectImageFiles(pCtx->sDirectory, pCtx->supportedEndings, pCtx->eSorting, pCtx->bSortAscending, &pCtx->bAbort, pCtx->resultList);
	bool bCompleted = !pCtx->bAbort.load(std::memory_order_relaxed);
	pCtx->bCompleted = bCompleted;
	HWND hNotifyWnd = pCtx->hNotifyWnd;
	UINT_PTR nToken = pCtx->nScanToken;
	HANDLE hDone = pCtx->hScanDone;
	if (hDone != NULL) {
		::SetEvent(hDone);
	}
	if (bCompleted && hNotifyWnd != NULL) {
		::PostMessage(hNotifyWnd, WM_FILELIST_SCAN_COMPLETED, 0, (LPARAM)nToken);
	}
	return 0;
}

void CFileList::MoveIterToLast() {
	std::list<CFileDesc>::iterator lastIter = m_iter;
	while (m_iter != m_fileList.end()) {
		lastIter = m_iter;
		m_iter++;
	}
	m_iter = lastIter;
}

std::list<CFileDesc>::iterator CFileList::FindFile(const CString& sName) {
	int nStart = sName.ReverseFind(_T('\\')) + 1;
	if (nStart == sName.GetLength()) {
		return m_fileList.begin();
	}
	std::list<CFileDesc>::iterator iter;
	for (iter = m_fileList.begin( ); iter != m_fileList.end( ); iter++ ) {
		if (_tcsicmp((LPCTSTR)sName + nStart, iter->GetTitle()) == 0) {
			return iter;
		}
	}
	return m_fileList.begin(); // in case the file was not found
}

CFileList* CFileList::WrapToNextImage() {
	if (m_next != NULL) {
		assert(sm_eMode != Helpers::NM_LoopDirectory);
		return m_next;
	}
	if (m_sDirectory.IsEmpty()) {
		return NULL;
	}

	if (sm_eMode == Helpers::NM_LoopDirectory) {
		return NULL;
	} else if (sm_eMode == Helpers::NM_LoopSameDirectoryLevel) {
		int nPos = m_sDirectory.ReverseFind(_T('\\'));
		if (nPos <= 0) {
			return NULL; // root dir - no siblings
		}
		CString sNextDirRoot = m_sDirectory.Left(nPos);
		CString sThisDirTitle = m_sDirectory.Right(m_sDirectory.GetLength() - nPos - 1);
		// collect all sibling folders
		Helpers::CLongFindFile fileFind;
		std::list<CString> dirList;
		if (fileFind.FindFile(sNextDirRoot + "\\*")) {
			if (fileFind.IsDirectory() && !fileFind.IsDots()) {
				dirList.push_back(fileFind.GetFileName());
			}
			while (fileFind.FindNextFile()) {
				if (fileFind.IsDirectory() && !fileFind.IsDots()) {
					dirList.push_back(fileFind.GetFileName());
				}
			}
		}
		if (dirList.size() == 0) {
			return NULL; // no sibling folders
		}
		dirList.sort([](const CString& a, const CString& b) {
			return CompareDirNames(a, b) < 0;
		});

		// now find the current folder and take the next in list
		// to handle the wrap around, two iterations are needed (in case the current folder is the last in the list)
		std::list<CString>::iterator iter;
		bool bFound = false;
		for (int nStep = 0; nStep < 2; nStep++) {
			for (iter = dirList.begin( ); iter != dirList.end( ); iter++ ) {
				if (iter->CompareNoCase(sThisDirTitle) == 0) {
					bFound = true;
				} else if (bFound) {
					CFileList* pNewList = TryCreateFileList(sNextDirRoot + '\\' + *iter + '\\', 0);
					if (pNewList != NULL) {
						return pNewList;
					}
				}
			}
		}
	} else if (sm_eMode == Helpers::NM_LoopSubDirectories) {
		std::unordered_set<std::wstring> visitedDirs;
		std::wstring rootKey = NormalizeDirKey(m_sDirectory);
		if (!rootKey.empty()) {
			visitedDirs.insert(rootKey);
		}
		CFileList* pFileList = FindFileRecursively(m_sDirectory, _T(""), false, m_nLevel, 0, visitedDirs);
		return pFileList;
	}
	return NULL;
}

CFileList* CFileList::FindFileRecursively(const CString& sDirectory, const CString& sFindAfter,
										  bool bSearchThisFolder, int nLevel, int nRecursion,
										  std::unordered_set<std::wstring>& visitedDirs) {
	const int MAX_SUBFOLDER_DEPTH = 64;
	if (sDirectory.IsEmpty() || nLevel < 0 || nLevel > MAX_SUBFOLDER_DEPTH || nRecursion > MAX_SUBFOLDER_DEPTH) {
		return NULL;
	}
	if (bSearchThisFolder) {
		std::wstring dirKey = NormalizeDirKey(sDirectory);
		if (dirKey.empty() || !visitedDirs.insert(dirKey).second) {
			return NULL; // guard against symlink/junction cycles
		}
		CFileList* pFileList = TryCreateFileList(sDirectory + "\\", nLevel);
		if (pFileList != NULL) {
			return pFileList;
		}
	}
	// create a list of all child directories
	Helpers::CLongFindFile fileFind;
	std::list<CString> dirList;
	if (fileFind.FindFile(sDirectory + "\\*")) {
		if (fileFind.IsDirectory() && !fileFind.IsDots()) {
			dirList.push_back(fileFind.GetFileName());
		}
		while (fileFind.FindNextFile()) {
			if (fileFind.IsDirectory() && !fileFind.IsDots()) {
				dirList.push_back(fileFind.GetFileName());
			}
		}
	}

	if (dirList.size() > 0) {
		dirList.sort([](const CString& a, const CString& b) {
			return CompareDirNames(a, b) < 0;
		});

		bool bSearchAll = sFindAfter.IsEmpty();
		for (std::list<CString>::iterator iter = dirList.begin(); iter != dirList.end(); ++iter) {
			// Comparing lexicographically/naturally survives deleted or renamed sFindAfter siblings
			if (bSearchAll || CompareDirNames(*iter, sFindAfter) > 0) {
				CFileList* pFileList = FindFileRecursively(sDirectory + "\\" + *iter, _T(""), true, nLevel + 1, nRecursion + 1, visitedDirs);
				if (pFileList != NULL) {
					return pFileList;
				}
			}
		}
	}

	// terminate recursion if on start level
	if (nLevel == 0) {
		return NULL;
	}

	if (nRecursion > 0) {
		return NULL; // this branch is not containing any images
	} else {
		// backtrack
		int nPos = sDirectory.ReverseFind(_T('\\'));
		if (nPos <= 0) {
			return NULL;
		}
		CString sParentDir = sDirectory.Left(nPos);
		CString sThisDir = sDirectory.Right(sDirectory.GetLength() - nPos - 1);
		return FindFileRecursively(sParentDir, sThisDir, false, nLevel - 1, max(0, nRecursion - 1), visitedDirs);
	}
}

CFileList* CFileList::WrapToPrevImage() {
	// Skip empty predecessor nodes so navigating backward never lands on an empty root/folder
	CFileList* pPrev = m_prev;
	while (pPrev != NULL && pPrev->m_fileList.empty()) {
		pPrev = pPrev->m_prev;
	}
	return (pPrev != NULL) ? pPrev : this;
}

void CFileList::NextInFolder() {
	if (m_fileList.size() > 0) {
		m_iter++;
		if (m_iter == m_fileList.end()) {
			m_iter = m_fileList.begin();
		}
	}
}

CFileList* CFileList::GotoFirstShown() {
	if (sm_eMode == Helpers::NM_LoopDirectory) {
		m_iter = m_iterStart;
		return this;
	}

	// Walk directly to chain head without mutating intermediate ancestors' iterators
	CFileList* pFirst = this;
	while (pFirst->m_prev != NULL) {
		pFirst = pFirst->m_prev;
	}
	while (pFirst->m_fileList.empty() && pFirst->m_next != NULL) {
		pFirst = pFirst->m_next;
	}
	pFirst->m_iter = pFirst->m_iterStart;
	return pFirst;
}

CFileList* CFileList::TryCreateFileList(const CString& directory, int nNewLevel) {
	// Check if we already had this directory in the loop, do not create a new loop
	std::wstring candidateKey = NormalizeDirKey(directory);
	CFileList* pList = this;
	while (pList != NULL) {
		if (!candidateKey.empty() && NormalizeDirKey(pList->m_sDirectory) == candidateKey) {
			return NULL;
		}
		pList = pList->m_prev;
	}

	// Do not hijack CDirectoryWatcher or spawn async scan while probing subfolders
	CFileList* pNewList = new CFileList(directory, m_directoryWatcher, CFileDesc::GetSorting(), CFileDesc::IsSortedAscending(), m_bWrapAroundFolder, nNewLevel, false, false, NULL);
	if (pNewList->m_fileList.size() > 0) {
		pNewList->m_prev = this;
		m_next = pNewList;
		return pNewList;
	} else {
		delete pNewList;
		return NULL;
	}
}

void CFileList::FindFiles() {
	const CSupportedEndings& endings = GetSupportedEndings();
	CollectImageFiles(m_sDirectory, endings.set, CFileDesc::GetSorting(), CFileDesc::IsSortedAscending(), NULL, m_fileList);
}

void CFileList::VerifyFiles() {
	std::list<CFileDesc>::iterator iter = m_fileList.begin();
	while (iter != m_fileList.end()) {
		if (::GetFileAttributes(iter->GetName()) == INVALID_FILE_ATTRIBUTES) {
			iter = m_fileList.erase(iter);
		}
		else {
			++iter;
		}
	}
}

bool CFileList::IsImageFile(const CString & sEnding) {
	CString sEndingLC = sEnding;
	sEndingLC.MakeLower();
	return IsSupportedEnding(GetSupportedEndings().set, sEndingLC);
}

bool CFileList::TryReadingSlideShowList(const CString & sSlideShowFile) {
	FILE *fptr;
	if ((fptr = _tfopen(sSlideShowFile,_T("rb"))) == NULL) {
		return false;
	}
	// Try to detect if this is a UTF16 Unicode text file or a ANSI or UTF-8 coded file
	const int NUMPROBE = 64;
	uint8 buff[NUMPROBE];
	bool bUnicode;
	bool bUTF8Marker = false;
	int nSeekPos = 0;
	int nRealProbe = (int)fread(buff, 1, NUMPROBE, fptr);
	if (nRealProbe < 16) {
		// file is too short for a good guess
		bUnicode = false;
	} else {
		if (buff[0] == 0xFF && buff[1] == 0xFE) {
			// Unicode byte order marker, only supporting little endian unicode files
			bUnicode = true;
			nSeekPos = 2;
		} else if (buff[0] == 0xEF && buff[1] == 0xBB && buff[2] == 0xBF) {
			// UTF-8 encoded text file
			bUTF8Marker = true;
		} else {
			// Use a heuristic in case the BOM is missing
			int nGood = 0;
			for (int i = 0; i < nRealProbe; i++) {
				if (i & 1) {
					if (buff[i] == 0) nGood++;
				} else {
					if (buff[i] != 0) nGood++;
				}
			}
			bUnicode = nGood > nRealProbe*2/3;
		}
	}

	bool bIsUTF8EncodedXML = strstr((char*)buff, "encoding=\"utf-8\"") != NULL;
	if (bUTF8Marker || bIsUTF8EncodedXML) {
		// UTF-8 encoded text file, open the file in UTF-8 mode, it will be read as Unicode
		fclose(fptr);
		if ((fptr = _tfopen(sSlideShowFile,_T("r, ccs=UTF-8"))) == NULL) {
			return false;
		}
		nSeekPos = bIsUTF8EncodedXML ? max(0, (int)(strchr((char*)buff, '<') - (char*)buff)) : 3;
		bUnicode = true;
	}

	int FILE_BUFFER_SIZE = CSettingsProvider::This().MaxSlideShowFileListSize() * 1024;
	char* fileBuffOrig = NULL;
	char* fileBuff = NULL;
	wchar_t* wideFileBuffOrig = NULL;
	wchar_t* wideFileBuff = NULL;
	fseek(fptr, nSeekPos, SEEK_SET);
	int nRealFileSizeChars = 0;
	if (bUnicode) {
		size_t nWideCapacity = (size_t)FILE_BUFFER_SIZE / sizeof(wchar_t);
		wideFileBuffOrig = new wchar_t[nWideCapacity];
		wideFileBuff = wideFileBuffOrig;
		nRealFileSizeChars = (int)fread(wideFileBuff, sizeof(wchar_t), nWideCapacity, fptr);
	} else {
		fileBuffOrig = new char[FILE_BUFFER_SIZE];
		fileBuff = fileBuffOrig;
		nRealFileSizeChars = (int)fread(fileBuff, 1, FILE_BUFFER_SIZE, fptr);
	}
	if (nRealFileSizeChars <= 0) {
		fclose(fptr);
		delete[] fileBuffOrig;
		delete[] wideFileBuffOrig;
		return true;
	}

	const int LINE_BUFF_SIZE = 512;
	TCHAR lineBuff[LINE_BUFF_SIZE + 1];
	bool bValid = true;
	int nTotalChars = 0;

	do {
		int nNumChars = 0;
		if (bUnicode) {
			wchar_t* pRunning = wideFileBuff;
			bool bIsNull = false;
			while (nTotalChars < nRealFileSizeChars && nNumChars < LINE_BUFF_SIZE && *pRunning != L'\n') {
				if (*pRunning == 0) {
					bIsNull = true;
				}
				pRunning++; nNumChars++; nTotalChars++;
			}
			bValid = nNumChars < LINE_BUFF_SIZE && !bIsNull;
			if (bValid) {
				memcpy(lineBuff, wideFileBuff, (pRunning - wideFileBuff)*sizeof(TCHAR));
			}
			wideFileBuff = pRunning+1;
			nTotalChars++;
		} else {
			char* pRunning = fileBuff;
			bool bIsNull = false;
			while (nTotalChars < nRealFileSizeChars && nNumChars < LINE_BUFF_SIZE && *pRunning != '\n') {
				if (*pRunning == 0) {
					bIsNull = true;
				}
				pRunning++; nNumChars++; nTotalChars++;
			}
			bValid = nNumChars < LINE_BUFF_SIZE && !bIsNull;
			if (bValid) {
				size_t nDummy;
				mbstowcs_s(&nDummy, lineBuff, LINE_BUFF_SIZE, fileBuff, pRunning - fileBuff);
			}
			fileBuff = pRunning+1;
			nTotalChars++;
		}
		if (!bValid) {
			// the file contains very long lines or null characters, it is most likely not a text file
			fclose(fptr);
			delete[] fileBuffOrig;
			delete[] wideFileBuffOrig;
			return false;
		}
		// one line in lineBuff, check if there is a valid file name
		bool bRelativePath = false;
		lineBuff[nNumChars] = _T('\n'); // force end
		lineBuff[nNumChars + 1] = 0; // terminate line string
		TCHAR* pStart = _tcsstr(lineBuff, _T("\\\\"));
		if (pStart == NULL) {
			pStart = _tcsstr(lineBuff+1, _T(":\\"));
			if (pStart != NULL) {
				pStart--;
			} else {
				// try to find file name with relative path
				const CSupportedEndings& endings = GetSupportedEndings();
				for (size_t i = 0; i < endings.ordered.size(); i++) {
					pStart = Helpers::stristr(lineBuff, (LPCTSTR)(CString(_T(".")) + endings.ordered[i].c_str()));
					if (pStart != NULL) {
						while (pStart >= lineBuff && *pStart != _T('"') && *pStart != _T('>')) pStart--;
						pStart++;
						bRelativePath = true;
						break;
					}
				}
			}
			
		}
		if (pStart != NULL) {
			// extract file name and add to list of files to show
			TCHAR* pEnd = pStart;
			while (*pEnd != _T('\r') && *pEnd != _T('\n') && *pEnd != _T('"') && *pEnd != _T('<')) {
				pEnd++;
			}
			*pEnd = 0;
			Helpers::CLongFindFile fileFind;
			CString sPath = bRelativePath ? (m_sDirectory + _T('\\') + pStart) : pStart;
			if (fileFind.FindFile(sPath)) {
				AddToFileList(m_fileList, fileFind, NULL);
			}
		}
	} while (nTotalChars < nRealFileSizeChars);

	fclose(fptr);
	delete[] fileBuffOrig;
	delete[] wideFileBuffOrig;
	return true;
}
