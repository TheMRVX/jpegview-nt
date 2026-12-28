#include "StdAfx.h"
#include "EXIFReader.h"
#include "ImageProcessingTypes.h"
#include "Helpers.h"
#include <cstdio>
#include <new>
#include <windows.h>

static void EXIFTrace(const char* fmt, ...) {
	char msg[512];
	va_list args;
	va_start(args, fmt);
	_vsnprintf_s(msg, sizeof(msg), _TRUNCATE, fmt, args);
	va_end(args);
	char path[MAX_PATH];
	GetTempPathA(MAX_PATH, path);
	strcat_s(path, "jpegview-nt-trace.log");
	FILE* f = nullptr;
	fopen_s(&f, path, "a");
	if (f) { fputs(msg, f); fputc('\n', f); fclose(f); }
}

double CEXIFReader::UNKNOWN_DOUBLE_VALUE = 283740261.192864;

static uint32 ReadUInt(void * ptr, bool bLittleEndian) {
	uint32 nValue = *((uint32*)ptr);
	if (!bLittleEndian) {
		return _byteswap_ulong(nValue);
	} else {
		return nValue;
	}
}

static void WriteUInt(void * ptr, uint32 nValue, bool bLittleEndian) {
	uint32 nVal = nValue;
	if (!bLittleEndian) {
		nVal = _byteswap_ulong(nVal);
	}
	*((uint32*)ptr) = nVal;
}

static uint16 ReadUShort(void * ptr, bool bLittleEndian) {
	uint16 nValue = *((uint16*)ptr);
	if (!bLittleEndian) {
		return _byteswap_ushort(nValue);
	} else {
		return nValue;
	}
}

static void WriteUShort(void * ptr, uint16 nValue, bool bLittleEndian) {
	uint16 nVal = nValue;
	if (!bLittleEndian) {
		nVal = _byteswap_ushort(nVal);
	}
	*((uint16*)ptr) = nVal;
}

static uint8* FindTag(uint8* ptr, uint8* ptrLast, uint16 nTag, bool bLittleEndian) {
	while (ptr < ptrLast) {
		if (ReadUShort(ptr, bLittleEndian) == nTag) {
			return ptr;
		}
		ptr += 12;
	}
	return NULL;
}

static uint8* FindTagWithFallback(uint8* pPrimary, uint8* pPrimaryLast, uint8* pFallback, uint8* pFallbackLast, uint16 nTag, bool bLittleEndian) {
	uint8* pTag = (pPrimary != NULL && pPrimaryLast != NULL) ? FindTag(pPrimary, pPrimaryLast, nTag, bLittleEndian) : NULL;
	if (pTag != NULL) {
		return pTag;
	}
	return (pFallback != NULL && pFallbackLast != NULL) ? FindTag(pFallback, pFallbackLast, nTag, bLittleEndian) : NULL;
}

static void ReadStringTag(CString & strOut, uint8* ptr, uint8* pTIFFHeader, const uint8* pApp1End, bool bLittleEndian, bool bTryReadAsUTF8 = false, uint32 maxLength = 65536) {
	try {
		if (ptr != NULL && ReadUShort(ptr + 2, bLittleEndian) == 2) {
			uint32 nSize = ReadUInt(ptr + 4, bLittleEndian);
			if (nSize > maxLength) {
				strOut.Empty();
				return;
			}
			LPCSTR pString = NULL;
			size_t nAvail = 0;
			if (nSize <= 4) {
				pString = (LPCSTR)(ptr + 8);
				nAvail = nSize;
			} else {
				uint32 nOffset = ReadUInt(ptr + 8, bLittleEndian);
				// Pointer-bounds invariant: verify pTIFFHeader + nOffset lies inside [pTIFFHeader, pApp1End)
				// before forming the pointer or scanning bytes so corrupt EXIF offsets cannot wrap or read OOB.
				if (pApp1End <= pTIFFHeader || (size_t)nOffset >= (size_t)(pApp1End - pTIFFHeader)) {
					strOut.Empty();
					return;
				}
				pString = (LPCSTR)(pTIFFHeader + nOffset);
				nAvail = min((size_t)nSize, (size_t)(pApp1End - (const uint8*)pString));
			}
			int nMaxChars = (int)strnlen(pString, nAvail);
			if (bTryReadAsUTF8) {
				CString strUTF8 = Helpers::TryConvertFromUTF8((uint8*)pString, nMaxChars);
				if (!strUTF8.IsEmpty()) {
					strOut = strUTF8;
					return;
				}
			}
			strOut = CString(pString, nMaxChars);
		} else {
			strOut.Empty();
		}
	} catch (...) {
		// EXIF corrupt?
		strOut.Empty();
	}
}

static void ReadUserCommentTag(CString & strOut, uint8* ptr, uint8* pTIFFHeader, const uint8* pApp1End, bool bLittleEndian) {
	try {
		if (ptr != NULL && ReadUShort(ptr + 2, bLittleEndian) == 7) {
			uint32 nSize = ReadUInt(ptr + 4, bLittleEndian);
			if (nSize > 10 && nSize <= 4096) {
				uint32 nOffset = ReadUInt(ptr + 8, bLittleEndian);
				// Pointer-bounds invariant: verify [pTIFFHeader + nOffset, +nSize) lies within [pTIFFHeader, pApp1End)
				// before adding nOffset so untrusted EXIF offsets cannot wrap or read out of bounds.
				if (pApp1End <= pTIFFHeader ||
					(size_t)nOffset > (size_t)(pApp1End - pTIFFHeader) ||
					(size_t)nSize > (size_t)(pApp1End - pTIFFHeader) - (size_t)nOffset) {
					strOut.Empty();
					return;
				}
				const uint8* pComment = pTIFFHeader + nOffset;
				if (memcmp(pComment, "ASCII\0", 6) == 0) {
					strOut = CString((LPCSTR)(pComment + 8), (int)(nSize - 8));
				} else if (memcmp(pComment, "UNICODE\0", 8) == 0) {
					bool bLE = bLittleEndian;
					const uint8* pData = pComment + 8;
					uint32 nDataBytes = nSize - 8;
					if (nDataBytes >= 2 && pData[0] == 0xFF && pData[1] == 0xFE) {
						bLE = true;
						nDataBytes -= 2;
						pData += 2;
					} else if (nDataBytes >= 2 && pData[0] == 0xFE && pData[1] == 0xFF) {
						bLE = false;
						nDataBytes -= 2;
						pData += 2;
					}
					int nWideChars = (int)(nDataBytes / 2);
					if (nWideChars > 0) {
						// Ownership & alignment invariant: decode UTF-16 byte pairs explicitly into an
						// aligned wchar_t[] buffer (freed with delete[] below) instead of casting char* to LPCWSTR.
						wchar_t* pWide = new(std::nothrow) wchar_t[nWideChars];
						if (pWide != NULL) {
							for (int i = 0; i < nWideChars; i++) {
								uint16 ch = bLE
									? (uint16)((uint16)pData[i * 2] | ((uint16)pData[i * 2 + 1] << 8))
									: (uint16)(((uint16)pData[i * 2] << 8) | (uint16)pData[i * 2 + 1]);
								pWide[i] = (wchar_t)ch;
							}
							strOut = CString(pWide, nWideChars);
							delete[] pWide;
						}
					} else {
						strOut.Empty();
					}
				}
			} // else comment is corrupt or too big
		}
	} catch (...) {
		// EXIF corrupt?
		strOut.Empty();
	}
}

static uint32 ReadLongTag(uint8* ptr, bool bLittleEndian) {
	if (ptr != NULL && ReadUShort(ptr + 2, bLittleEndian) == 4) {
		return ReadUInt(ptr + 8, bLittleEndian);
	} else {
		return 0;
	}
}

static uint16 ReadShortTag(uint8* ptr, bool bLittleEndian) {
	if (ptr != NULL && ReadUShort(ptr + 2, bLittleEndian) == 3) {
		return ReadUShort(ptr + 8, bLittleEndian);
	} else {
		return 0;
	}
}

static uint32 ReadShortOrLongTag(uint8* ptr, bool bLittleEndian) {
	if (ptr != NULL) {
		uint16 nType = ReadUShort(ptr + 2, bLittleEndian);
		if (nType == 3) {
			return ReadUShort(ptr + 8, bLittleEndian);
		} else if (nType == 4) {
			return ReadUInt(ptr + 8, bLittleEndian);
		}
	}
	return 0;
}

static void WriteShortTag(uint8* ptr, uint16 nValue, bool bLittleEndian) {
	if (ptr != NULL && ReadUShort(ptr + 2, bLittleEndian) == 3) {
		WriteUShort(ptr + 8, nValue, bLittleEndian);
	}
}

static void WriteLongTag(uint8* ptr, uint32 nValue, bool bLittleEndian) {
	if (ptr != NULL && ReadUShort(ptr + 2, bLittleEndian) == 4) {
		WriteUInt(ptr + 8, nValue, bLittleEndian);
	}
}

static int ReadRationalTag(Rational & rational, uint8* ptr, uint8* pTIFFHeader, const uint8* pApp1End, int index, bool bLittleEndian) {
	rational.Numerator = 0;
	rational.Denominator = 0;
	if (ptr != NULL) {
		uint16 nType = ReadUShort(ptr + 2, bLittleEndian);
		uint32 nCount = ReadUInt(ptr + 4, bLittleEndian);
		if (index >= 0 && (uint32)index < nCount) {
			if (nType == 5 || nType == 10) {
				// Pointer-bounds invariant: verify the 8-byte rational lies inside [pTIFFHeader, pApp1End)
				// without integer wraparound on either x86 or x64 before reading numerator and denominator.
				size_t nSpan = (pApp1End > pTIFFHeader) ? (size_t)(pApp1End - pTIFFHeader) : 0;
				size_t nBaseOffset = (size_t)ReadUInt(ptr + 8, bLittleEndian);
				if (nSpan < 8 || nBaseOffset > nSpan - 8 || (size_t)index > (nSpan - 8 - nBaseOffset) / 8) {
					return 0;
				}
				size_t nOffset = nBaseOffset + (size_t)index * 8;
				rational.Numerator = ReadUInt(pTIFFHeader + nOffset, bLittleEndian);
				rational.Denominator = ReadUInt(pTIFFHeader + nOffset + 4, bLittleEndian);
				if (rational.Numerator != 0 && rational.Denominator != 0) {
					// Calculate the ggT
					uint32 nModulo;
					uint32 nA = (nType == 10) ? abs((int)rational.Numerator) : rational.Numerator;
					uint32 nB = (nType == 10) ? abs((int)rational.Denominator) : rational.Denominator;
					do {
						nModulo = nA % nB;
						nA = nB;
						nB = nModulo;
					} while (nB != 0);
					// normalize
					if (nType == 10) {
						rational.Numerator = (int)rational.Numerator / (int)nA;
						rational.Denominator = (int)rational.Denominator / (int)nA;
					}
					else {
						rational.Numerator /= nA;
						rational.Denominator /= nA;
					}
				}
			}
		}
		return nType;
	}
	return 0;
}

static int ReadRationalTag(Rational & rational, uint8* ptr, uint8* pTIFFHeader, const uint8* pApp1End, bool bLittleEndian) {
	return ReadRationalTag(rational, ptr, pTIFFHeader, pApp1End, 0, bLittleEndian);
}

static bool ReadSignedRationalTag(SignedRational & rational, uint8* ptr, uint8* pTIFFHeader, const uint8* pApp1End, bool bLittleEndian) {
	return ReadRationalTag((Rational &)rational, ptr, pTIFFHeader, pApp1End, bLittleEndian) != 0;
}

static double ReadDoubleTag(uint8* ptr, uint8* pTIFFHeader, const uint8* pApp1End, int index, bool bLittleEndian) {
	Rational rational(0, 0);
	int nType = ReadRationalTag(rational, ptr, pTIFFHeader, pApp1End, index, bLittleEndian);
	if (rational.Denominator != 0) {
		if (nType == 5) {
			return (double)rational.Numerator / rational.Denominator;
		} else {
			int nNum = rational.Numerator;
			int nDenum = rational.Denominator;
			return (double)nNum/nDenum;
		}
	}
	return CEXIFReader::UNKNOWN_DOUBLE_VALUE;
}

static double ReadDoubleTag(uint8* ptr, uint8* pTIFFHeader, const uint8* pApp1End, bool bLittleEndian) {
	return ReadDoubleTag(ptr, pTIFFHeader, pApp1End, 0, bLittleEndian);
}

bool CEXIFReader::ParseDateString(SYSTEMTIME & date, const CString& str) {
	int nYear, nMonth, nDay, nHour, nMin, nSec;
	if (_stscanf(str, _T("%d:%d:%d %d:%d:%d"), &nYear, &nMonth, &nDay, &nHour, &nMin, &nSec) == 6) {
		date.wYear = nYear;
		date.wMonth = nMonth;
		date.wDay = nDay;
		date.wHour = nHour;
		date.wMinute = nMin;
		date.wSecond = nSec;
		date.wMilliseconds = 0;
		date.wDayOfWeek = 0;
		return true;
	}
	return false;
}

CEXIFReader::CEXIFReader(void* pApp1Block, EImageFormat eImageFormat)
	: m_exposureTime{ 0, 0 },
	m_acqDate{ 0 },
	m_dateTime{ 0 }
{
	m_bFlashFired = false;
	m_bFlashFlagPresent = false;
	m_dFocalLength = m_dExposureBias = m_dFNumber = UNKNOWN_DOUBLE_VALUE;
	m_nISOSpeed = 0;
	m_nImageOrientation = 0;
	m_pTagOrientation = NULL;
	m_bLittleEndian = true;
	m_nThumbWidth = -1;
	m_nThumbHeight = -1;
	m_pLastIFD0 = NULL;
	m_pIFD1 = NULL;
	m_pLastIFD1 = NULL;
	m_bHasJPEGCompressedThumbnail = false;
	m_nJPEGThumbStreamLen = 0;
	m_pLatitude = NULL;
	m_pLongitude = NULL;
	m_dAltitude = UNKNOWN_DOUBLE_VALUE;

	m_pApp1 = (uint8*)pApp1Block;
	EXIFTrace("[EXIF] CEXIFReader ctor  pApp1=%p", m_pApp1);
	// APP1 marker
	if (m_pApp1[0] != 0xFF || m_pApp1[1] != 0xE1) {
		EXIFTrace("[EXIF] not APP1 marker -> return");
		return;
	}
	int nApp1Size = m_pApp1[2]*256 + m_pApp1[3] + 2;
	EXIFTrace("[EXIF] app1Size=%d", nApp1Size);
	if (nApp1Size < 18) {
		return;
	}
	const uint8* pApp1End = m_pApp1 + nApp1Size;

	// Read TIFF header
	uint8* pTIFFHeader = m_pApp1 + 10;
	bool bLittleEndian;
	if (*(short*)pTIFFHeader == 0x4949) {
		bLittleEndian = true;
	} else if (*(short*)pTIFFHeader == 0x4D4D) {
		bLittleEndian = false;
	} else {
		return;
	}
	m_bLittleEndian = bLittleEndian;

	uint8* pIFD0 = pTIFFHeader + ReadUInt(pTIFFHeader + 4, bLittleEndian);
	if (pIFD0 - m_pApp1 + 2 > nApp1Size || pIFD0 < m_pApp1) {
		return;
	}
	// Read IFD0
	uint16 nNumTags = ReadUShort(pIFD0, bLittleEndian);
	pIFD0 += 2;
	uint8* pLastIFD0 = pIFD0 + nNumTags*12;
	if (pLastIFD0 - m_pApp1 + 4 > nApp1Size) {
		return;
	}
	uint32 nOffsetIFD1 = ReadUInt(pLastIFD0, bLittleEndian);
	m_pLastIFD0 = pLastIFD0;

	// image orientation
	uint8* pTagOrientation = NULL;
	// orientation tags must be ignored for JXL and HEIF/AVIF
	if (eImageFormat != IF_JXL && eImageFormat != IF_HEIF && eImageFormat != IF_AVIF) {
		pTagOrientation = FindTag(pIFD0, pLastIFD0, 0x112, bLittleEndian);
	}
	if (pTagOrientation != NULL) {
		m_nImageOrientation = ReadShortTag(pTagOrientation, bLittleEndian);
	}
	m_pTagOrientation = pTagOrientation;

	uint8* pTagModel = FindTag(pIFD0, pLastIFD0, 0x110, bLittleEndian);
	ReadStringTag(m_sModel, pTagModel, pTIFFHeader, pApp1End, bLittleEndian);

	uint8* pTagImageDesc = FindTag(pIFD0, pLastIFD0, 0x10E, bLittleEndian);
	ReadStringTag(m_sImageDescription, pTagImageDesc, pTIFFHeader, pApp1End, bLittleEndian, true);

	// Add the manufacturer name if not contained in model name
	if (!m_sModel.IsEmpty()) {
		CString sMake;
		uint8* pTagMake = FindTag(pIFD0, pLastIFD0, 0x10F, bLittleEndian);
		ReadStringTag(sMake, pTagMake, pTIFFHeader, pApp1End, bLittleEndian);
		if (!sMake.IsEmpty()) {
			int nSpace = sMake.Find(_T(' '));
			CString sMakeL(nSpace > 0 ? sMake.Left(nSpace) : sMake);
			if (m_sModel.Find(sMakeL) == -1) {
				m_sModel = sMakeL + _T(" ") + m_sModel;
			}
		}
	}

	uint8* pTagSoftware = FindTag(pIFD0, pLastIFD0, 0x0131, bLittleEndian);
	ReadStringTag(m_sSoftware, pTagSoftware, pTIFFHeader, pApp1End, bLittleEndian);

	uint8* pTagModDate = FindTag(pIFD0, pLastIFD0, 0x0132, bLittleEndian);
	CString sModDate;
	ReadStringTag(sModDate, pTagModDate, pTIFFHeader, pApp1End, bLittleEndian);
	ParseDateString(m_dateTime, sModDate);

	uint8* pTagGPSIFD = FindTag(pIFD0, pLastIFD0, 0x8825, bLittleEndian);
	if (pTagGPSIFD != NULL) {
		ReadGPSData(pTIFFHeader, pTagGPSIFD, nApp1Size, bLittleEndian);
	}

	// Read EXIF IFD (non-fatal if absent/invalid so IFD0 shooting tags and IFD1 thumbnail still parse)
	uint8* pEXIFIFD = NULL;
	uint8* pLastEXIF = NULL;
	uint8* pTagEXIFIFD = FindTag(pIFD0, pLastIFD0, 0x8769, bLittleEndian);
	if (pTagEXIFIFD != NULL) {
		uint32 nOffsetEXIF = ReadLongTag(pTagEXIFIFD, bLittleEndian);
		// Pointer-bounds invariant: verify ExifIFD header (2 bytes) and tag table (nExifTags * 12)
		// lie inside [pTIFFHeader, pApp1End) without overflow; fall back to IFD0 if absent/invalid.
		size_t nTiffSpan = (size_t)(pApp1End - pTIFFHeader);
		if (nOffsetEXIF != 0 && (size_t)nOffsetEXIF <= nTiffSpan && nTiffSpan - (size_t)nOffsetEXIF >= 2) {
			uint8* pCandidate = pTIFFHeader + nOffsetEXIF;
			uint16 nExifTags = ReadUShort(pCandidate, bLittleEndian);
			pCandidate += 2;
			size_t nRemain = (size_t)(pApp1End - pCandidate);
			if ((size_t)nExifTags <= nRemain / 12) {
				pEXIFIFD = pCandidate;
				pLastEXIF = pCandidate + (size_t)nExifTags * 12;
			}
		}
	}

	uint8* pTagAcquisitionDate = FindTagWithFallback(pEXIFIFD, pLastEXIF, pIFD0, pLastIFD0, 0x9003, bLittleEndian);
	CString sAcqDate;
	ReadStringTag(sAcqDate, pTagAcquisitionDate, pTIFFHeader, pApp1End, bLittleEndian);
	ParseDateString(m_acqDate, sAcqDate);

	uint8* pTagExposureTime = FindTagWithFallback(pEXIFIFD, pLastEXIF, pIFD0, pLastIFD0, 0x829A, bLittleEndian);
	ReadRationalTag(m_exposureTime, pTagExposureTime, pTIFFHeader, pApp1End, bLittleEndian);

	uint8* pTagExposureBias = FindTagWithFallback(pEXIFIFD, pLastEXIF, pIFD0, pLastIFD0, 0x9204, bLittleEndian);
	m_dExposureBias = ReadDoubleTag(pTagExposureBias, pTIFFHeader, pApp1End, bLittleEndian);

	uint8* pTagFlash = FindTagWithFallback(pEXIFIFD, pLastEXIF, pIFD0, pLastIFD0, 0x9209, bLittleEndian);
	uint16 nFlash = ReadShortTag(pTagFlash, bLittleEndian);
	m_bFlashFired = (nFlash & 1) != 0;
	m_bFlashFlagPresent = pTagFlash != NULL;

	uint8* pTagFocalLength = FindTagWithFallback(pEXIFIFD, pLastEXIF, pIFD0, pLastIFD0, 0x920A, bLittleEndian);
	m_dFocalLength = ReadDoubleTag(pTagFocalLength, pTIFFHeader, pApp1End, bLittleEndian);

	uint8* pTagFNumber = FindTagWithFallback(pEXIFIFD, pLastEXIF, pIFD0, pLastIFD0, 0x829D, bLittleEndian);
	m_dFNumber = ReadDoubleTag(pTagFNumber, pTIFFHeader, pApp1End, bLittleEndian);

	uint8* pTagISOSpeed = FindTagWithFallback(pEXIFIFD, pLastEXIF, pIFD0, pLastIFD0, 0x8827, bLittleEndian);

	uint8* pTagISOSpeed2 = FindTagWithFallback(pEXIFIFD, pLastEXIF, pIFD0, pLastIFD0, 0x8833, bLittleEndian);

	m_nISOSpeed = (pTagISOSpeed != NULL) ? ReadShortTag(pTagISOSpeed, bLittleEndian) :
		ReadLongTag(pTagISOSpeed2, bLittleEndian);

	uint8* pTagUserComment = FindTagWithFallback(pEXIFIFD, pLastEXIF, pIFD0, pLastIFD0, 0x9286, bLittleEndian);
	ReadUserCommentTag(m_sUserComment, pTagUserComment, pTIFFHeader, pApp1End, bLittleEndian);
	// Samsung Galaxy puts this useless comment into each JPEG, just ignore
	if (m_sUserComment == "User comments") {	
		m_sUserComment = "";
	}

	// https://exiv2.org/tags.html
	// uint8* pTagXPComment = FindTag(pIFD0, pLastIFD0, 0x9c9c, bLittleEndian);  // this is the XPComment tag to resolve this issue https://github.com/sylikc/jpegview/issues/72 , but I'm not sure how to decode it


	if (nOffsetIFD1 != 0) {
		EXIFTrace("[EXIF] IFD1 start  nOffsetIFD1=%u  app1Size=%d", nOffsetIFD1, nApp1Size);
		m_pIFD1 = pTIFFHeader + nOffsetIFD1;
		if (m_pIFD1 - m_pApp1 + 2 > nApp1Size || m_pIFD1 < m_pApp1) {
			EXIFTrace("[EXIF] IFD1 offset out of bounds -> return");
			return;
		}
		nNumTags = ReadUShort(m_pIFD1, bLittleEndian);
		m_pIFD1 += 2;
		uint8* pLastIFD1 = m_pIFD1 + nNumTags*12;
		if (pLastIFD1 - m_pApp1 > nApp1Size) {
			EXIFTrace("[EXIF] IFD1 tag range out of bounds -> return");
			return;
		}
		m_pLastIFD1 = pLastIFD1;
		uint8* pTagCompression = FindTag(m_pIFD1, pLastIFD1, 0x103, bLittleEndian);
		if (pTagCompression == NULL) {
			EXIFTrace("[EXIF] IFD1 compression tag not found -> return");
			return;
		}
		if (ReadShortTag(pTagCompression, bLittleEndian) == 6) {
			EXIFTrace("[EXIF] IFD1 compressed thumbnail");
			// compressed
			uint8* pTagOffsetSOI = FindTag(m_pIFD1, pLastIFD1, 0x0201, bLittleEndian);
			uint8* pTagJPEGLen = FindTag(m_pIFD1, pLastIFD1, 0x0202, bLittleEndian);
			if (pTagOffsetSOI != NULL && pTagJPEGLen != NULL) {
				uint32 nOffsetSOI = ReadLongTag(pTagOffsetSOI, bLittleEndian);
				uint32 nJPEGBytes = ReadLongTag(pTagJPEGLen, bLittleEndian);
				// The thumbnail must lie inside the APP1 block; saving rebuilds the EXIF block from this length
				if ((unsigned __int64)nOffsetSOI + nJPEGBytes > (unsigned __int64)(nApp1Size - 10)) {
					EXIFTrace("[EXIF] thumbnail range out of bounds -> return");
					return;
				}
				uint8* pSOI = pTIFFHeader + nOffsetSOI;
				EXIFTrace("[EXIF] thumbnail SOI rel_offset=%u  nJPEGBytes=%u  pSOI-app1=%td  app1Size=%d",
					nOffsetSOI, nJPEGBytes, pSOI - m_pApp1, nApp1Size);
				uint8* pSOF = (uint8*) Helpers::FindJPEGMarker(pSOI, nJPEGBytes, 0xC0);
				EXIFTrace("[EXIF] FindJPEGMarker(SOF0) returned %p", pSOF);
				if (pSOF != NULL) {
					m_nThumbWidth = pSOF[7]*256 + pSOF[8];
					m_nThumbHeight = pSOF[5]*256 + pSOF[6];
					m_nJPEGThumbStreamLen = nJPEGBytes;
					m_bHasJPEGCompressedThumbnail = true;
					EXIFTrace("[EXIF] thumb size %dx%d", m_nThumbWidth, m_nThumbHeight);
				}
			}
		} else {
			// uncompressed
			uint8* pTagThumbWidth = FindTag(m_pIFD1, pLastIFD1, 0x0001, bLittleEndian);
			uint8* pTagThumbHeight = FindTag(m_pIFD1, pLastIFD1, 0x0101, bLittleEndian);
			if (pTagThumbWidth != NULL && pTagThumbHeight != NULL) {
				m_nThumbWidth = ReadShortOrLongTag(pTagThumbWidth, bLittleEndian);
				m_nThumbHeight = ReadShortOrLongTag(pTagThumbHeight, bLittleEndian);
			}
		}
	}
	EXIFTrace("[EXIF] CEXIFReader ctor done  thumbW=%d thumbH=%d hasJPEGThumb=%d",
		m_nThumbWidth, m_nThumbHeight, (int)m_bHasJPEGCompressedThumbnail);
}

CEXIFReader::~CEXIFReader(void) {
	delete m_pLatitude;
	delete m_pLongitude;
}

void CEXIFReader::WriteImageOrientation(int nOrientation) {
	if (m_pTagOrientation != NULL && ImageOrientationPresent()) {
		WriteShortTag(m_pTagOrientation, nOrientation, m_bLittleEndian);
	}
}

void CEXIFReader::DeleteThumbnail() {
	if (m_pLastIFD0 != NULL) {
		*m_pLastIFD0 = 0;
	}
}

void CEXIFReader::UpdateJPEGThumbnail(unsigned char* pJPEGStream, int nStreamLen, int nEXIFBlockLenCorrection, CSize sizeThumb) {
	if (!m_bHasJPEGCompressedThumbnail) {
		return;
	}
	uint8* pTagOffsetSOI = FindTag(m_pIFD1, m_pLastIFD1, 0x0201, m_bLittleEndian);
	uint32 nOffsetSOI = ReadLongTag(pTagOffsetSOI, m_bLittleEndian);
	uint8* pTIFFHeader = m_pApp1 + 10;
	uint8* pSOI = pTIFFHeader + nOffsetSOI;
	memcpy(pSOI + 2, pJPEGStream, nStreamLen);

	uint8* pTagJPEGBytes = FindTag(m_pIFD1, m_pLastIFD1, 0x0202, m_bLittleEndian);
	WriteLongTag(pTagJPEGBytes, nStreamLen + 2, m_bLittleEndian);
	int nNewApp1Size = m_pApp1[2]*256 + m_pApp1[3] + nEXIFBlockLenCorrection;
	m_pApp1[2] = nNewApp1Size >> 8;
	m_pApp1[3] = nNewApp1Size & 0xFF;
}

void CEXIFReader::ReadGPSData(uint8* pTIFFHeader, uint8* pTagGPSIFD, int nApp1Size, bool bLittleEndian) {
	const uint8* pApp1End = m_pApp1 + nApp1Size;
	uint32 nOffsetGPS = ReadLongTag(pTagGPSIFD, bLittleEndian);
	if (nOffsetGPS == 0) {
		return;
	}
	uint8* pGPSIFD = pTIFFHeader + nOffsetGPS;
	if (pGPSIFD - m_pApp1 + 2 > nApp1Size || pGPSIFD < m_pApp1) {
		return;
	}
	int nNumTags = ReadUShort(pGPSIFD, bLittleEndian);
	pGPSIFD += 2;
	uint8* pLastGPS = pGPSIFD + nNumTags * 12;
	if (pLastGPS - m_pApp1 > nApp1Size) {
		return;
	}

	uint8* pTagLatitudeRef = FindTag(pGPSIFD, pLastGPS, 0x1, bLittleEndian);
	if (pTagLatitudeRef == NULL)
		return;
	CString latitudeRef;
	ReadStringTag(latitudeRef, pTagLatitudeRef, pTIFFHeader, pApp1End, bLittleEndian, false, 2);

	uint8* pTagLatitude = FindTag(pGPSIFD, pLastGPS, 0x2, bLittleEndian);
	m_pLatitude = ReadGPSCoordinate(pTIFFHeader, pTagLatitude, pApp1End, latitudeRef, bLittleEndian);

	uint8* pTagLongitudeRef = FindTag(pGPSIFD, pLastGPS, 0x3, bLittleEndian);
	if (pTagLongitudeRef == NULL)
		return;
	CString longitudeRef;
	ReadStringTag(longitudeRef, pTagLongitudeRef, pTIFFHeader, pApp1End, bLittleEndian, false, 2);

	uint8* pTagLongitude = FindTag(pGPSIFD, pLastGPS, 0x4, bLittleEndian);
	m_pLongitude = ReadGPSCoordinate(pTIFFHeader, pTagLongitude, pApp1End, longitudeRef, bLittleEndian);

	uint8* pTagAltitude = FindTag(pGPSIFD, pLastGPS, 0x6, bLittleEndian);
	if (pTagAltitude != NULL) {
		m_dAltitude = ReadDoubleTag(pTagAltitude, pTIFFHeader, pApp1End, bLittleEndian);
		uint8* pTagAltitudeRef = FindTag(pGPSIFD, pLastGPS, 0x5, bLittleEndian);
		if (pTagAltitudeRef != NULL && *(pTagAltitudeRef + 8) == 1) {
			m_dAltitude *= -1;
		}
	}
}

GPSCoordinate* CEXIFReader::ReadGPSCoordinate(uint8* pTIFFHeader, uint8* pTagLatOrLong, const uint8* pApp1End, LPCTSTR reference, bool bLittleEndian) {
	if (pTagLatOrLong == NULL)
		return NULL;
	double dDeg = ReadDoubleTag(pTagLatOrLong, pTIFFHeader, pApp1End, 0, bLittleEndian);
	double dMin = ReadDoubleTag(pTagLatOrLong, pTIFFHeader, pApp1End, 1, bLittleEndian);
	double dSec = ReadDoubleTag(pTagLatOrLong, pTIFFHeader, pApp1End, 2, bLittleEndian);
	if (dDeg == UNKNOWN_DOUBLE_VALUE || dMin == UNKNOWN_DOUBLE_VALUE || dSec == UNKNOWN_DOUBLE_VALUE)
		return NULL;

	return new GPSCoordinate(reference, dDeg, dMin, dSec);
}
