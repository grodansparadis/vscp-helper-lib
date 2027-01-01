// vscphelperlib.cpp : Defines the initialization routines for the Windows DLL.
//
// This file is part of the VSCP (http://www.vscp.org)
//
// The MIT License (MIT)
//
// Copyright (C) 2000-2027 Åke Hedman and contributors, The VSCP Project,
// <akhe@vscp.org>
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#ifdef WIN32
#include <pch.h>
#include <winsock2.h>
#endif

#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <cstring>
#include <memory>
#include <functional>
#include <mutex>
#include <new>
#include <vector>
#include <openssl/crypto.h>
#ifndef WIN32
#include <unistd.h>
#endif

#include <canal.h>
#include <canaldlldef.h>
#include <crc.h>
#include <vscp.h>
#include <vscpcanaldeviceif.h>
#include <vscpdatetime.h>
#include <guid.h>
#include <vscp-guid-parser.h>
#include <vscphelper.h>
#include <vscpunitexpr.h>
#include <vscphelperlogging.h>
#include <vscpremotetcpif.h>

#include "vscphelperlib.h"
#include "libversion.h"

#ifdef WIN32
#include "windows/libvscphelper.h"
#else
#include "linux/libvscphelper.h"
#endif

#ifdef WIN32
#define DllExport __declspec(dllexport)
#else
#define DllExport
#endif

static_assert(VSCPHELPER_LOG_LEVEL_TRACE == VSCP_HELPER_LOG_LEVEL_TRACE &&
              VSCPHELPER_LOG_LEVEL_DEBUG == VSCP_HELPER_LOG_LEVEL_DEBUG &&
              VSCPHELPER_LOG_LEVEL_INFO == VSCP_HELPER_LOG_LEVEL_INFO &&
              VSCPHELPER_LOG_LEVEL_WARN == VSCP_HELPER_LOG_LEVEL_WARN &&
              VSCPHELPER_LOG_LEVEL_ERROR == VSCP_HELPER_LOG_LEVEL_ERROR &&
              VSCPHELPER_LOG_LEVEL_CRITICAL == VSCP_HELPER_LOG_LEVEL_CRITICAL &&
              VSCPHELPER_LOG_LEVEL_OFF == VSCP_HELPER_LOG_LEVEL_OFF,
              "Public and VSCP core logging levels must match");

extern "C" HELPERLIB_API int
vscphlp_configureLogging(int consoleLevel,
                         int fileLevel,
                         const char* filePath,
                         size_t maxFileSize,
                         size_t maxFiles)
{
    return vscphelper_configureLogging(consoleLevel, fileLevel, filePath, maxFileSize, maxFiles);
}

extern "C" HELPERLIB_API int
vscphlp_disableLogging(void)
{
    return vscphelper_disableLogging();
}

extern "C" HELPERLIB_API int
vscphlp_flushLogging(void)
{
    return vscphelper_flushLogging();
}

extern "C" HELPERLIB_API const char*
vscphlp_getLastLoggingError(void)
{
    return vscphelper_getLastLoggingError();
}

struct vscphlpobj
{
    VscpRemoteTcpIf* m_pvscpif;
    VscpCanalDeviceIf* m_pcanalif;
};

//-----------------------------------------------------------------------------
//                     T C P / I P  I N T E R F A C E
//-----------------------------------------------------------------------------

//-------------------------------------------------------------------------
//
// To use any of the methods below this point you have to
// obtain a handle first with vscphlp_gethandle and remember
// to release it with vscphlp_releasehandle when you are done.
//
//-------------------------------------------------------------------------

///////////////////////////////////////////////////////////////////////////////
// vscphlp_newSession
//

extern "C" long 
vscphlp_newSession(void)
{
#ifdef WIN32
    WORD wVersionRequested;
    WSADATA wsaData;
    int err;

    wVersionRequested = MAKEWORD(2, 2);
    err = WSAStartup(wVersionRequested, &wsaData);
    if (err != 0) {
        // Tell the user that we could not find a usable
        // Winsock DLL.
        return VSCP_ERROR_ERROR;
    };
#endif

    VscpRemoteTcpIf* pvscpif = new VscpRemoteTcpIf;
    if (NULL == pvscpif) {
        return 0;
    }

    return addDriverObject(pvscpif);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_closeSession
//

extern "C" void 
vscphlp_closeSession(long handle)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL != pvscpif) {
        pvscpif->doCmdClose();
    }

#ifdef WIN32
    // Cleanup
    WSACleanup();
#endif

    removeDriverObject(handle);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_setResponseTimeout
//

extern "C" int
vscphlp_setResponseTimeout(long handle, unsigned long timeout)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    pvscpif->setResponseTimeout(timeout);
    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_setAfterCommandSleep
//

extern "C" int
vscphlp_setAfterCommandSleep(long handle, unsigned short sleeptime)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    pvscpif->setAfterCommandSleep(sleeptime);
    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_setKeepAlive
//
// OS TCP keepalive for connections opened after the call (0 = off).

extern "C" DllExport int
vscphlp_setKeepAlive(long handle, unsigned long idle)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }
    if (static_cast<unsigned long long>(idle) > 0xffffffffULL) {
        return VSCP_ERROR_PARAMETER;
    }

    pvscpif->setKeepAlive(static_cast<uint32_t>(idle));
    return VSCP_ERROR_SUCCESS;
}

extern "C" DllExport int
vscphlp_enableTLS(long handle, int enable)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    pvscpif->enableTLS(enable != 0);
    return VSCP_ERROR_SUCCESS;
}

extern "C" DllExport int
vscphlp_setTLSAutoSelect(long handle)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    pvscpif->setTLSAutoSelect();
    return VSCP_ERROR_SUCCESS;
}

extern "C" DllExport int
vscphlp_setTLSMode(long handle, int mode)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    switch (mode) {
        case static_cast<int>(VscpRemoteTcpIf::tls_mode::auto_select):
        case static_cast<int>(VscpRemoteTcpIf::tls_mode::force_tls):
        case static_cast<int>(VscpRemoteTcpIf::tls_mode::force_plain):
            pvscpif->setTLSMode(static_cast<VscpRemoteTcpIf::tls_mode>(mode));
            return VSCP_ERROR_SUCCESS;
        default:
            return VSCP_ERROR_PARAMETER;
    }
}

extern "C" DllExport int
vscphlp_getTLSMode(long handle, int* pMode)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }
    if (NULL == pMode) {
        return VSCP_ERROR_PARAMETER;
    }

    *pMode = static_cast<int>(pvscpif->getTLSMode());
    return VSCP_ERROR_SUCCESS;
}

extern "C" DllExport int
vscphlp_setTLSOptions(long handle,
                     int verifyPeer,
                     const char* caFile,
                     const char* caPath,
                     const char* certFile,
                     const char* keyFile,
                     const char* keyPassword)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    pvscpif->setTLSOptions(verifyPeer != 0,
                           caFile ? caFile : "",
                           caPath ? caPath : "",
                           certFile ? certFile : "",
                           keyFile ? keyFile : "",
                           keyPassword ? keyPassword : "");
    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_isConnected
//

extern "C" int
vscphlp_isConnected(const long handle)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    return pvscpif->isConnected() ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_doCommand
//

extern "C" int
vscphlp_doCommand(long handle, const char* cmd)

{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    std::string strCmd = std::string(cmd);
    return pvscpif->doCommand(strCmd);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_checkReply
//

extern "C" int
vscphlp_checkReply(long handle, int bClear)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->checkReturnValue(bClear ? true : false) ? VSCP_ERROR_SUCCESS
                                                            : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_clearLocalInputQueue
//

extern "C" int
vscphlp_clearLocalInputQueue(long handle)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    pvscpif->doClrInputQueue();
    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_OpenInterface
//

extern "C" int
vscphlp_openInterface(long handle, const char* pInterface, unsigned long flags)
{
    std::string strInterface;
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    strInterface = std::string(pInterface);
    return pvscpif->doCmdOpen(strInterface, flags);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_open
//

extern "C" int
vscphlp_open(const long handle,
             const char* pHostname,
             const char* pUsername,
             const char* pPassword)
{
    std::string strHostname;
    std::string strUsername;
    std::string strPassword;

    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    strHostname = std::string(pHostname);
    strUsername = std::string(pUsername);
    strPassword = std::string(pPassword);

    return pvscpif->doCmdOpen(strHostname, strUsername, strPassword);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_close
//

extern "C" int
vscphlp_close(long handle)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdClose();
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_noop
//

extern "C" int
vscphlp_noop(long handle)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdNOOP();
}

///////////////////////////////////////////////////////////////////////////////
// Binary VSCP link protocol
//

extern "C" DllExport int
vscphlp_doCmdBinary(long handle)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    return pvscpif->doCmdBinary();
}

extern "C" DllExport int
vscphlp_isBinaryMode(long handle, int* pBinaryMode)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }
    if (NULL == pBinaryMode) {
        return VSCP_ERROR_PARAMETER;
    }

    *pBinaryMode = pvscpif->isConnected() && pvscpif->isBinaryMode() ? 1 : 0;
    return VSCP_ERROR_SUCCESS;
}

extern "C" DllExport int
vscphlp_sendBinaryFrame(long handle, const unsigned char* frame, size_t frameSize)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }
    if (NULL == frame || !frameSize || frameSize > UINT16_MAX) {
        return VSCP_ERROR_PARAMETER;
    }
    if (pvscpif->getBinaryAuthenticationAlgorithm() != VSCP_ENCRYPTION_NONE) {
        if (frameSize < 5 || frameSize > 8144 || (frame[0] & 0x0f) ||
            ((frame[0] >> 4) > 1 && (frame[0] >> 4) < 14)) {
            return VSCP_ERROR_PARAMETER;
        }
        const uint16_t expectedCrc = (static_cast<uint16_t>(frame[frameSize - 2]) << 8) |
                                     frame[frameSize - 1];
        if (crcSlow(frame + 1, static_cast<int>(frameSize - 3)) != expectedCrc) {
            return VSCP_ERROR_INVALID_FRAME;
        }
    }

    try {
        return pvscpif->sendBinaryFrame(std::vector<uint8_t>(frame, frame + frameSize));
    }
    catch (const std::bad_alloc&) {
        return VSCP_ERROR_MEMORY;
    }
}

extern "C" DllExport int
vscphlp_receiveBinaryFrame(long handle,
                          unsigned char** frame,
                          size_t* frameSize,
                          uint32_t timeout)
{
    if (NULL == frame || NULL == frameSize) {
        return VSCP_ERROR_PARAMETER;
    }
    *frame = NULL;
    *frameSize = 0;

    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    try {
        std::vector<uint8_t> received;
        int result = pvscpif->receiveBinaryFrame(received, timeout);
        if (VSCP_ERROR_SUCCESS != result) {
            return result;
        }

        unsigned char* output = new (std::nothrow) unsigned char[received.size()];
        if (NULL == output) {
            // A consumed frame cannot be recovered after allocation failure.
            pvscpif->doCmdClose();
            return VSCP_ERROR_MEMORY;
        }
        std::copy(received.begin(), received.end(), output);
        *frame = output;
        *frameSize = received.size();
        return VSCP_ERROR_SUCCESS;
    }
    catch (const std::bad_alloc&) {
        pvscpif->doCmdClose();
        return VSCP_ERROR_MEMORY;
    }
}

extern "C" DllExport void
vscphlp_freeBinaryFrame(unsigned char* frame)
{
    delete[] frame;
}

static bool
validFrameKeys(int algorithm, const unsigned char* key, size_t keyLength,
               const unsigned char* hmacKey, size_t hmacKeyLength);

extern "C" DllExport int
vscphlp_setBinarySecurity(long handle, int algorithm, const unsigned char* key,
                         size_t keyLength, const unsigned char* hmacKey, size_t hmacKeyLength)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }
    if (algorithm < VSCP_ENCRYPTION_NONE || algorithm > VSCP_ENCRYPTION_AES256) {
        return VSCP_ERROR_PARAMETER;
    }
    if (pvscpif->isConnected() && pvscpif->isBinaryMode()) {
        return VSCP_ERROR_PARAMETER;
    }
    if (algorithm == VSCP_ENCRYPTION_NONE) {
        if (keyLength || hmacKeyLength) {
            return VSCP_ERROR_PARAMETER;
        }
        pvscpif->clearBinaryAuthentication();
        return VSCP_ERROR_SUCCESS;
    }
    if (!validFrameKeys(algorithm, key, keyLength, hmacKey, hmacKeyLength)) {
        return VSCP_ERROR_PARAMETER;
    }
    return pvscpif->setBinaryAuthentication(static_cast<uint8_t>(algorithm), key,
                                            keyLength, hmacKey);
}

extern "C" DllExport int
vscphlp_getBinarySecurity(long handle, int* pAlgorithm)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }
    if (NULL == pAlgorithm) {
        return VSCP_ERROR_PARAMETER;
    }
    *pAlgorithm = pvscpif->getBinaryAuthenticationAlgorithm();
    return VSCP_ERROR_SUCCESS;
}

static bool
validFrameKeys(int algorithm, const unsigned char* key, size_t keyLength,
               const unsigned char* hmacKey, size_t hmacKeyLength)
{
    const size_t required = algorithm == VSCP_ENCRYPTION_AES128 ? 16 :
                            algorithm == VSCP_ENCRYPTION_AES192 ? 24 :
                            algorithm == VSCP_ENCRYPTION_AES256 ? 32 : 0;
    return required && key && keyLength == required && hmacKey && hmacKeyLength == 32 &&
           CRYPTO_memcmp(key, hmacKey, required) != 0;
}

extern "C" DllExport int
vscphlp_encryptFrameV1(unsigned char* output, size_t capacity, size_t* outputLength,
                      const unsigned char* input, size_t inputLength,
                      const unsigned char* key, size_t keyLength,
                      const unsigned char* hmacKey, size_t hmacKeyLength,
                      const unsigned char* iv, size_t ivLength, int algorithm)
{
    if (NULL == outputLength) {
        return VSCP_ERROR_PARAMETER;
    }
    *outputLength = 0;
    if (NULL == output || NULL == input || inputLength < 5 || inputLength > 0x1fff ||
        (iv ? ivLength != 16 : ivLength != 0)) {
        return VSCP_ERROR_PARAMETER;
    }
    if (algorithm == VSCP_ENCRYPTION_FROM_TYPE_BYTE) {
        algorithm = input[0] & 0x0f;
    }
    if (!validFrameKeys(algorithm, key, keyLength, hmacKey, hmacKeyLength)) {
        return VSCP_ERROR_PARAMETER;
    }
    const size_t required = 1 + ((inputLength - 1) / 16 + 1) * 16 + 32;
    if (required > 0x1fff) {
        return VSCP_ERROR_SIZE;
    }
    if (capacity < required) {
        return VSCP_ERROR_BUFFER_TO_SMALL;
    }
    try {
        const size_t length = vscp_encryptFrameV1(output, capacity, input, inputLength,
                                                  key, hmacKey, iv, static_cast<uint8_t>(algorithm));
        if (!length) {
            return VSCP_ERROR_ERROR;
        }
        *outputLength = length;
        return VSCP_ERROR_SUCCESS;
    }
    catch (const std::bad_alloc&) {
        return VSCP_ERROR_MEMORY;
    }
}

extern "C" DllExport int
vscphlp_decryptFrameV1(unsigned char* output, size_t capacity, size_t* outputLength,
                      const unsigned char* input, size_t inputLength,
                      const unsigned char* key, size_t keyLength,
                      const unsigned char* hmacKey, size_t hmacKeyLength)
{
    if (NULL == outputLength) {
        return VSCP_ERROR_PARAMETER;
    }
    *outputLength = 0;
    if (NULL == output || NULL == input || inputLength < 49 || inputLength > 0x1fff ||
        (inputLength - 33) % 16) {
        return VSCP_ERROR_PARAMETER;
    }
    if (!validFrameKeys(input[0] & 0x0f, key, keyLength, hmacKey, hmacKeyLength)) {
        return VSCP_ERROR_PARAMETER;
    }
    try {
        std::vector<uint8_t> plaintext(inputLength);
        const size_t length = vscp_decryptFrameV1(plaintext.data(), plaintext.size(),
                                                  input, inputLength, key, hmacKey);
        if (!length) {
            return VSCP_ERROR_INVALID_FRAME;
        }
        if (capacity < length) {
            OPENSSL_cleanse(plaintext.data(), plaintext.size());
            return VSCP_ERROR_BUFFER_TO_SMALL;
        }
        std::copy(plaintext.begin(), plaintext.begin() + length, output);
        OPENSSL_cleanse(plaintext.data(), plaintext.size());
        *outputLength = length;
        return VSCP_ERROR_SUCCESS;
    }
    catch (const std::bad_alloc&) {
        return VSCP_ERROR_MEMORY;
    }
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_clearDaemonEventQueue
//

extern "C" int
vscphlp_clearDaemonEventQueue(long handle)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdClear();
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_sendEvent
//

extern "C" int
vscphlp_sendEvent(long handle, const vscpEvent* pEvent)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdSend(pEvent);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_sendEventEx
//

extern "C" int
vscphlp_sendEventEx(long handle, const vscpEventEx* pEvent)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdSendEx(pEvent);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_receiveEvent
//

extern "C" int
vscphlp_receiveEvent(long handle, vscpEvent* pEvent)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdReceive(pEvent);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_receiveEventEx
//

extern "C" int
vscphlp_receiveEventEx(long handle, vscpEventEx* pEvent)
{
  VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
  if (NULL == pvscpif) {
      return VSCP_ERROR_INVALID_HANDLE;
  }

  // Check that we are connected
  if (!pvscpif->isConnected()) {
      return VSCP_ERROR_CONNECTION;
  }

  return pvscpif->doCmdReceiveEx(pEvent);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_blockingReceiveEvent
//

extern "C" int
vscphlp_blockingReceiveEvent(long handle,
                             vscpEvent* pEvent,
                             unsigned long timeout)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdBlockingReceive(pEvent, timeout);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_blockingReceiveEventEx
//

extern "C" int
vscphlp_blockingReceiveEventEx(long handle,
                               vscpEventEx* pEvent,
                               unsigned long timeout)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdBlockingReceive(pEvent, timeout);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_isDataAvailable
//

extern "C" int
vscphlp_isDataAvailable(long handle, unsigned int* pCount)
{
    if (nullptr == pCount) {
        return VSCP_ERROR_PARAMETER;
    }

    *pCount = 0;

    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    int rv;
    rv = pvscpif->doCmdDataAvailable();
    if (rv < 0) {
        return VSCP_ERROR_ERROR;
    }

    *pCount = rv;

    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getStatus
//

extern "C" int
vscphlp_getStatus(long handle, vscp_status_t* pStatus)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdStatus(pStatus);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getStatistics
//

extern "C" int
vscphlp_getStatistics(long handle, vscp_statistics_t* pStatistics)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdStatistics(pStatistics);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_setFilter
//

extern "C" int
vscphlp_setFilter(long handle, const vscpEventFilter* pFilter)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdFilter(pFilter);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getVersion
//

extern "C" int
vscphlp_getVersion(long handle,
                   unsigned char* pMajorVer,
                   unsigned char* pMinorVer,
                   unsigned char* pSubMinorVer)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdVersion(pMajorVer, pMinorVer, pSubMinorVer);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getVersionString
//

extern "C" DllExport const char*
vscphlp_getVersionString(void)
{
    return VSCP_HELPER_LIB_VERSION;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getDLLVersion
//

extern "C" int
vscphlp_getDLLVersion(long handle, unsigned long* pVersion)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    *pVersion = pvscpif->doCmdDLLVersion();

    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getVendorString
//

extern "C" int
vscphlp_getVendorString(long handle, char* pVendorStr, size_t len)
{
    if (NULL == pVendorStr) {
        return VSCP_ERROR_PARAMETER;
    }

    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    std::string str = std::string(pvscpif->doCmdVendorString());
    memset(pVendorStr, 0, len);
#ifdef WIN32
    strncpy(pVendorStr, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(pVendorStr, str.c_str(), std::min(strlen(str.c_str()), len));
#endif

    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getDriverInfo
//

extern "C" int
vscphlp_getDriverInfo(long handle, char* pInfoStr, size_t len)
{
    if (NULL == pInfoStr) {
        return VSCP_ERROR_PARAMETER;
    }

    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    std::string str = std::string(pvscpif->doCmdGetDriverInfo());
    memset(pInfoStr, 0, len);
#ifdef WIN32
    strncpy(pInfoStr, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(pInfoStr, str.c_str(), std::min(strlen(str.c_str()), len));
#endif

    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getGUID
//

extern "C" int
vscphlp_getGUID(long handle, unsigned char* pGUID)
{
    if (NULL == pGUID) {
        return VSCP_ERROR_PARAMETER;
    }

    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    cguid GUID;
    int rv = pvscpif->doCmdGetGUID(GUID);
    memcpy(pGUID, GUID.getGUID(), 16);

    return rv;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_setGUID
//

extern "C" int
vscphlp_setGUID(long handle, const unsigned char* pGUID)
{
    if (NULL == pGUID) {
        return VSCP_ERROR_PARAMETER;
    }

    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    cguid guid;
    guid.getFromArray(pGUID);

    return pvscpif->doCmdSetGUID(guid);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_shutDownServer
//

extern "C" int
vscphlp_shutDownServer(long handle)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdShutDown();
}

// Old name, kept for old callers
extern "C" int
vscphlp_serverShutDown(long handle)
{
    return vscphlp_shutDownServer(handle);
}

/*!
    This command sets an open interface in the receive loop (RCVLOOP).
    It does nothing other then putting the interface in the loop mode and
    checking that it went there.

    Note! The only way to terminate this receive loop is to close the session
   with 'CLOSE' or sending 'QUITLOOP' . \param handle to server object \return
   CANAL_ERROR_SUCCESS if success CANAL_ERROR_GENERIC if not.
 */

extern "C" int
vscphlp_enterReceiveLoop(const long handle)
{
    // Get VSCP TCP/IP object
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdEnterReceiveLoop();
}

extern "C" DllExport int
vscphlp_setSingleChannelReceiveLoop(long handle, int enable)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    return pvscpif->setSingleChannelReceiveLoop(enable != 0);
}

extern "C" DllExport int
vscphlp_isSingleChannelReceiveLoopEnabled(long handle, int* pEnabled)
{
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }
    if (NULL == pEnabled) {
        return VSCP_ERROR_PARAMETER;
    }

    *pEnabled = pvscpif->isSingleChannelReceiveLoopEnabled() ? 1 : 0;
    return VSCP_ERROR_SUCCESS;
}

/*!
    Quit the receiveloop
*/
extern "C" int
vscphlp_quitReceiveLoop(const long handle)
{
    // Get VSCP TCP/IP object
    VscpRemoteTcpIf* pvscpif = getDriverObject(handle);
    if (NULL == pvscpif) {
        return VSCP_ERROR_INVALID_HANDLE;
    }

    // Check that we are connected
    if (!pvscpif->isConnected()) {
        return VSCP_ERROR_CONNECTION;
    }

    return pvscpif->doCmdQuitReceiveLoop();
}

////////////////////////////////////////////////////////////////////////////////
//                              H E L P E R S
////////////////////////////////////////////////////////////////////////////////

// * * * * *    G E N E R A L   * * * * *

/*!
    \fn long vscphlp_readStringValue( const char * pStrValue )
    \brief Read a value (decimal or hex) from a string.
        \return The converted number.
*/
extern "C" unsigned long
vscphlp_readStringValue(const char* pStrValue)
{
    std::string strVal;
    strVal = std::string(pStrValue);

    return vscp_readStringValue(strVal);
}


extern "C" int
vscphlp_replaceBackslash(char* pStr)
{
    if (NULL == pStr) {
        return VSCP_ERROR_ERROR;
    }

    std::string str = std::string(pStr);
    str = vscp_replaceBackslash(str);
    strcpy(pStr, str.c_str());
    return VSCP_ERROR_SUCCESS;
}

// * * * * *  E V E N T - H E L P E R S * * * * *

/*!
    \fn bool vscphlp_convertVSCPtoEx( vscpEventEx *pEventEx,
                                    const vscpEvent *pEvent )
    \brief Convert VSCP standard event form to ex. form.
*/

extern "C" int
vscphlp_convertVSCPtoEx(vscpEventEx* pEventEx, const vscpEvent* pEvent)
{
    return vscp_convertEventToEventEx(pEventEx, pEvent) ? VSCP_ERROR_SUCCESS
                                                        : VSCP_ERROR_ERROR;
}

/*!
    \fn bool vscphlp_convertVSCPfromEx( vscpEvent *pEvent,
                                        const vscpEventEx *pEventEx )
    \brief Convert VSCP ex. event form to standard form.
*/

extern "C" int
vscphlp_convertVSCPfromEx(vscpEvent* pEvent, const vscpEventEx* pEventEx)
{
    return vscp_convertEventExToEvent(pEvent, pEventEx) ? VSCP_ERROR_SUCCESS
                                                        : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_newVSCPevent( vscpEvent **ppEvent )
    \brief Create a new VSCP event.
*/

extern "C" int
vscphlp_newVSCPevent(vscpEvent** ppEvent)
{
    return vscp_newEvent(ppEvent) ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn void vscphlp_deleteVSCPevent( vscpEvent *pEvent )
    \brief Delete VSCP event.
*/

extern "C" void
vscphlp_deleteVSCPevent(vscpEvent* pEvent)
{
    return vscp_deleteEvent(pEvent);
}

/*!
    \fn void vscphlp_deleteVSCPevent_v2( vscpEvent **ppEvent )
    \brief Delete and null VSCP event.
*/
extern "C" void
vscphlp_deleteVSCPevent_v2(vscpEvent** ppEvent)
{
    return vscp_deleteEvent_v2(ppEvent);
}

/*!
    \fn void vscphlp_deleteVSCPeventEx( vscpEventEx *pEventEx )
    \brief Delete VSCP event ex.
*/
extern "C" void
vscphlp_deleteVSCPeventEx(vscpEventEx** ppEventEx)
{
    return vscp_deleteEventEx(ppEventEx);
}

/*!
    \fn unsigned char vscphlp_getVscpPriority( const vscpEvent *pEvent )
    \brief Get VSCP priority.
*/
extern "C" unsigned char
vscphlp_getVscpPriority(const vscpEvent* pEvent)
{
    return vscp_getEventPriority(pEvent);
}


extern "C" unsigned char
vscphlp_getVscpPriorityEx(const vscpEventEx* pEvent)
{
    return vscp_getEventExPriority(pEvent);
}

/*!
    \fn void vscphlp_setVscpPriority( vscpEvent *pEvent, unsigned char priority
   ) \brief Set VSCP priority.
*/

extern "C" void
vscphlp_setVscpPriority(vscpEvent* pEvent, unsigned char priority)
{
    vscp_setEventPriority(pEvent, priority);
}

extern "C" void
vscphlp_setVscpPriorityEx(vscpEventEx* pEvent, unsigned char priority)
{
    vscp_setEventExPriority(pEvent, priority);
}

/*!
    \fn vscphlp_getVSCPheadFromCANALid( const unsigned long id )
    \brief Get the VSCP head from a CANAL message id (CANAL id).
*/

extern "C" unsigned char
vscphlp_getVSCPheadFromCANALid(const unsigned long id)
{
    return vscp_getHeadFromCANALid(id);
}

/*!
    \fn vscphlp_getVSCPclassFromCANALid( const unsigned long id )
    \brief Get the VSCP class from a CANAL message id (CANAL id).
*/

extern "C" unsigned short
vscphlp_getVSCPclassFromCANALid(const unsigned long id)
{
    return vscp_getVscpClassFromCANALid(id);
}

/*!
    \fn unsigned short vscphlp_getVSCPtypeFromCANALid( const unsigned long id )
    \brief Get the VSCP type from a a CANAL message id (CANAL id).
*/

extern "C" unsigned short
vscphlp_getVSCPtypeFromCANALid(const unsigned long id)
{
    return vscp_getVscpTypeFromCANALid(id);
}

/*!
    \fn unsigned short vscphlp_getVSCPnicknameFromCANALid( const unsigned long
   id ) \brief Get the VSCP nickname from a a CANAL message id (CANAL id).
*/

extern "C" unsigned char
vscphlp_getVSCPnicknameFromCANALid(const unsigned long id)
{
    return vscp_getNicknameFromCANALid(id);
}

/*!
    \fn unsigned long vscphlp_getCANALidFromVSCPdata( const unsigned char
   priority, const unsigned short vscp_class, const unsigned short vscp_type )
    \brief Construct a CANAL id (CANAL id ) from VSCP.
*/

extern "C" unsigned long
vscphlp_getCANALidFromData(const unsigned char priority,
                           const unsigned short vscp_class,
                           const unsigned short vscp_type)
{
    return vscp_getCANALidFromData(priority, vscp_class, vscp_type);
}

/*!
    \fn unsigned long vscphlp_getCANALidFromVSCPevent( const vscpEvent *pEvent )
    \brief Get CANAL id (CAN id) from VSCP event.
*/

extern "C" unsigned long
vscphlp_getCANALidFromEvent(const vscpEvent* pEvent)
{
    return vscp_getCANALidFromEvent(pEvent);
}

/*!
    \fn unsigned long vscphlp_getCANALidFromVSCPevent( const vscpEvent *pEvent )
    \brief Get CANAL id (CAN id) from VSCP event.
*/

extern "C" unsigned long
vscphlp_getCANALidFromEventEx(const vscpEventEx* pEvent)
{
    return vscp_getCANALidFromEventEx(pEvent);
}

/*!
    \fn unsigned short vscphlp_calc_crc_Event( vscpEvent *pEvent, short bSet )
    \brief Calculate VSCP crc.
*/

extern "C" unsigned short
vscphlp_calc_crc_Event(vscpEvent* pEvent, short bSet)
{
    return vscp_calc_crc_Event(pEvent, bSet);
}

/*!
    \fn unsigned short vscphlp_calc_crc_EventEx( vscpEvent *pEvent, short bSet )
    \brief Calculate VSCP crc.
*/

extern "C" unsigned short
vscphlp_calc_crc_EventEx(vscpEventEx* pEvent, short bSet)
{
    return vscp_calc_crc_EventEx(pEvent, bSet);
}

// * * * * *   G U I D  H E L P E R S    * * * * *

/*!
        calcCRC4GUIDArray

        \param Pointer to GUID array (MSB-LSB order)
        \return crc for GUID.
  */

extern "C" unsigned char
vscphlp_calcCRC4GUIDArray(unsigned char* pguid)
{
    return vscp_calcCRC4GUIDArray(pguid);
}

/*!
  calcCRC4GUIDString

  \param Pointer to GUID array (MSB-LSB order)
  \return crc for GUID.
*/

extern "C" unsigned char
vscphlp_calcCRC4GUIDString(const char* strguid)
{
    std::string str = std::string(strguid);
    return vscp_calcCRC4GUIDString(str);
}

/*!
    \fn bool vscphlp_getGuidFromString( vscpEvent *pEvent, const char * pGUID )
    \brief Write GUID into VSCP event from string.
*/

extern "C" int
vscphlp_getGuidFromString(vscpEvent* pEvent, const char* pGUID)
{
    std::string strGUID = std::string(pGUID);
    return vscp_setEventGuidFromString(pEvent, strGUID) ? VSCP_ERROR_SUCCESS
                                                        : VSCP_ERROR_ERROR;
}

/*!
    \fn bool vscphlp_getGuidFromStringEx( vscpEventEx *pEvent, const char *
   pGUID ) \brief Write GUID into VSCP event from string.
*/


extern "C" int
vscphlp_getGuidFromStringEx(vscpEventEx* pEvent, const char* pGUID)
{
    std::string strGUID = std::string(pGUID);
    return vscp_setEventExGuidFromString(pEvent, strGUID) ? VSCP_ERROR_SUCCESS
                                                          : VSCP_ERROR_ERROR;
}

/*!
    \fn bool vscphlp_getGuidFromStringToArray( uint8_t *pGUID, const char * pStr
   ) \brief Write GUID from string into array.
*/

extern "C" int
vscphlp_getGuidFromStringToArray(uint8_t* pGUID, const char* pStr)
{
    std::string strGUID = std::string(pStr);
    return vscp_getGuidFromStringToArray(pGUID, strGUID) ? VSCP_ERROR_SUCCESS
                                                         : VSCP_ERROR_ERROR;
}

/*!
    \fn bool vscphlp_parseGuid( uint8_t *pGUID, const char * pStr
   ) \brief Write extended GUID from string into array.
*/

extern "C" int
vscphlp_parseGuid(uint8_t* pGUID, const char* pStr)
{
    return cguid::vscp_guid_parse(pGUID, pStr, nullptr);
}

/*!
    \fn bool vscphlp_writeGuidToString( const vscpEvent *pEvent, char *pStr, int
   size ) \brief Write GUID from VSCP event to string.
*/

extern "C" int
vscphlp_writeGuidToString(const vscpEvent* pEvent, char* pStr, size_t len)
{
    bool rv;

    std::string strGUID;
    rv = vscp_writeGuidToString(strGUID, pEvent);
    memset(pStr, 0, len);
#ifdef WIN32
    strncpy(pStr, strGUID.c_str(), min(strlen(strGUID.c_str()), len));
#else
    strncpy(pStr, strGUID.c_str(), std::min(strlen(strGUID.c_str()), len));
#endif
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn bool vscphlp_writeGuidToStringEx( const vscpEventEx *pEvent, char * pStr
   ) \brief Write GUID froom VSCP event to string.
*/

extern "C" int
vscphlp_writeGuidToStringEx(const vscpEventEx* pEvent, char* pStr, size_t len)
{
    bool rv;

    std::string strGUID;
    rv = vscp_writeGuidToStringEx(strGUID, pEvent);
    memset(pStr, 0, len);
#ifdef WIN32
    strncpy(pStr, strGUID.c_str(), min(strlen(strGUID.c_str()), len));
#else
    strncpy(pStr, strGUID.c_str(), std::min(strlen(strGUID.c_str()), len));
#endif
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn bool vscphlp_writeGuidToString4Rows( const vscpEvent *pEvent,
                                            std::string& strGUID )
    \brief Write GUID from VSCP event to string with four bytes on each
    row seperated by \r\n.
*/

extern "C" int
vscphlp_writeGuidToString4Rows(const vscpEvent* pEvent,
                               char* strGUID,
                               size_t len)
{
    std::string str = std::string(strGUID);
    bool rv = vscp_writeGuidToString4Rows(str, pEvent);
    memset(strGUID, 0, len);
#ifdef WIN32
    strncpy(strGUID, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(strGUID, str.c_str(), std::min(strlen(str.c_str()), len));
#endif

    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn bool vscphlp_writeGuidToString4RowsEx( const vscpEvent *pEvent,
                                            std::string& strGUID )
    \brief Write GUID from VSCP event to string with four bytes on each
    row seperated by \r\n.
*/

extern "C" int
vscphlp_writeGuidToString4RowsEx(const vscpEventEx* pEvent,
                                 char* strGUID,
                                 size_t len)
{
    std::string str = std::string(strGUID);
    bool rv = vscp_writeGuidToString4RowsEx(str, pEvent);

    memset(strGUID, 0, len);
#ifdef WIN32
    strncpy(strGUID, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(strGUID, str.c_str(), std::min(strlen(str.c_str()), len));
#endif

    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn bool vscphlp_writeGuidArrayToString( const unsigned char * pGUID,
                                            std::string& strGUID,
                                            int size )
    \brief Write GUID from byte array to string.
*/

extern "C" int
vscphlp_writeGuidArrayToString(const unsigned char* pGUID,
                               char* strGUID,
                               size_t len)
{
    std::string str;
    bool rv = vscp_writeGuidArrayToString(str, pGUID);

    memset(strGUID, 0, len);
#ifdef WIN32
    strncpy(strGUID, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(strGUID, str.c_str(), std::min(strlen(str.c_str()), len));
#endif
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn bool vscphlp_isGUIDEmpty( unsigned char *pGUID )
    \brief Check if GUID is empty (all nills).
*/

extern "C" int
vscphlp_isGUIDEmpty(unsigned char* pGUID)
{
    return vscp_isGUIDEmpty(pGUID) ? 1 : 0;
}

/*!
    \fn bool vscphlp_isSameGUID( const unsigned char *pGUID1,
                                const unsigned char *pGUID2 )
    \brief Check if two GUID's is equal to each other.
*/

extern "C" int
vscphlp_isSameGUID(const unsigned char* pGUID1, const unsigned char* pGUID2)
{
    return vscp_isSameGUID(pGUID1, pGUID2) ? 1 : 0;
}

/*!
    \fn bool vscphlp_reverseGUID(unsigned char *pGUID)
    \brief Reverse a GUID
*/

extern "C" int
vscphlp_reverseGUID(unsigned char* pGUID)
{
    return vscp_reverseGUID(pGUID) ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

// * * * * *   F I L T E R  * * * * *

/*!
    \fn void vscphlp_clearVSCPFilter( vscpEventFilter *pFilter )
    \brief Clear VSCP filter.
*/

extern "C" void
vscphlp_clearVSCPFilter(vscpEventFilter* pFilter)
{
    return vscp_clearVSCPFilter(pFilter);
}

/*!
    \fn void vscphlp_clearVSCPFilter( vscpEventFilter *pFilter )
    \brief Clear VSCP filter.
*/

extern "C" void
vscphlp_copyVSCPFilter(vscpEventFilter* pToFilter,
                       const vscpEventFilter* pFromFilter)
{
    return vscp_copyVSCPFilter(pToFilter, pFromFilter);
}

/*!
    \fn bool readFilterFromString( vscpEventFilter *pFilter, std::string&
   strFilter ) \brief Read a filter from a string \param pFilter Filter
   structure to write filter to. \param strFilter Filter in string form
            filter-priority, filter-class, filter-type, filter-GUID
    \return true on success, fals eon failure.
*/

extern "C" int
vscphlp_readFilterFromString(vscpEventFilter* pFilter, const char* strFilter)
{
    std::string str = std::string(strFilter);
    return vscp_readFilterFromString(pFilter, str) ? VSCP_ERROR_SUCCESS
                                                   : VSCP_ERROR_ERROR;
}

/*!
    \fn bool readMaskFromString( vscpEventFilter *pFilter, std::string& strMask
   ) \brief Read a mask from a string \param pFilter Filter structure to write
   mask to. \param strMask Mask in string form mask-priority, mask-class,
   mask-type, mask-GUID \return true on success, fals eon failure.
*/

extern "C" int
vscphlp_readMaskFromString(vscpEventFilter* pFilter, const char* strMask)
{
    std::string str = std::string(strMask);
    return vscp_readMaskFromString(pFilter, str) ? VSCP_ERROR_SUCCESS
                                                 : VSCP_ERROR_ERROR;
}

/*!
    \fn bool writeFilterToString( vscpEventFilter *pFilter, std::string&
   strFilter ) \brief Write a filter to a string \param pFilter Filter structure
   to write filter to. \param strFilter Will get filter in string form
            filter-priority, filter-class, filter-type, filter-GUID
    \return true on success, fals eon failure.
*/

extern "C" int
vscphlp_writeFilterToString(vscpEventFilter* pFilter, char* strFilter)
{
    int rv;
    std::string str;

    rv = vscp_writeFilterToString(str, pFilter) ? VSCP_ERROR_SUCCESS
                                                : VSCP_ERROR_ERROR;
    if (VSCP_ERROR_SUCCESS == rv)
        memcpy(strFilter, (const char*)str.c_str(), strlen(str.c_str()));

    return rv;
}

/*!
    \fn bool writeMaskToString( vscpEventFilter *pFilter, std::string& strMask )
    \brief Write a mask to a string
    \param pFilter Filter structure to write mask to.
    \param strMask Will get mask in string form
            mask-priority, mask-class, mask-type, mask-GUID
    \return true on success, fals eon failure.
*/

extern "C" int
vscphlp_writeMaskToString(vscpEventFilter* pFilter, char* strMask)
{
    int rv;
    std::string str;

    rv = vscp_writeMaskToString(str, pFilter) ? VSCP_ERROR_SUCCESS
                                              : VSCP_ERROR_ERROR;
    if (VSCP_ERROR_SUCCESS == rv)
        memcpy(strMask, (const char*)str.c_str(), strlen(str.c_str()));

    return rv;
}

/*!
    \fn bool vscphlp_doLevel2Filter( const vscpEvent *pEvent,
                                    const vscpEventFilter *pFilter )
    \brief Check VSCP filter condition.
*/

extern "C" int
vscphlp_doLevel2Filter(const vscpEvent* pEvent, const vscpEventFilter* pFilter)
{
    return vscp_doLevel2Filter(pEvent, pFilter) ? VSCP_ERROR_SUCCESS
                                                : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_convertCanalToEvent( vscpEvent *pvscpEvent,
                                            const canalMsg *pcanalMsg,
                                            unsigned char *pGUID,
                                            bool bCAN )
    \brief Convert CANAL message to VSCP event.
*/

extern "C" int
vscphlp_convertCanalToEvent(vscpEvent* pvscpEvent,
                            const canalMsg* pcanalMsg,
                            unsigned char* pGUID)
{
    return vscp_convertCanalToEvent(pvscpEvent, pcanalMsg, pGUID)
             ? VSCP_ERROR_SUCCESS
             : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_convertCanalToEvent( vscpEvent *pvscpEvent,
                                            const canalMsg *pcanalMsg,
                                            unsigned char *pGUID,
                                            bool bCAN )
    \brief Convert CANAL message to VSCP event.
*/

extern "C" int
vscphlp_convertCanalToEventEx(vscpEventEx* pvscpEvent,
                              const canalMsg* pcanalMsg,
                              unsigned char* pGUID)
{
    return vscp_convertCanalToEventEx(pvscpEvent, pcanalMsg, pGUID)
             ? VSCP_ERROR_SUCCESS
             : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_convertEventToCanal( canalMsg *pcanalMsg,
                                           const vscpEvent *pvscpEvent )
    \brief Convert VSCP event to CANAL message.
*/

extern "C" int
vscphlp_convertEventToCanal(canalMsg* pcanalMsg, const vscpEvent* pvscpEvent)
{
    return vscp_convertEventToCanal(pcanalMsg, pvscpEvent) ? VSCP_ERROR_SUCCESS
                                                           : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_convertEventExToCanal( canalMsg *pcanalMsg,
                                            const vscpEventEx *pvscpEvent )
    \brief Convert VSCP event to CANAL message.
*/

extern "C" int
vscphlp_convertEventExToCanal(canalMsg* pcanalMsg,
                              const vscpEventEx* pvscpEvent)
{
    return vscp_convertEventExToCanal(pcanalMsg, pvscpEvent)
             ? VSCP_ERROR_SUCCESS
             : VSCP_ERROR_ERROR;
}

/*!
    \fn unsigned long vscphlp_makeTimeStamp( void )
    \brief Get VSCP timestamp.
*/

extern "C" unsigned long
vscphlp_makeTimeStamp(void)
{
    return vscp_makeTimeStamp();
}

/*!
    \fn int vscphlp_setEventDateTimeBlock( vscpEvent *pEvent )
    \brief date/time stamp for event.
*/

extern "C" int
vscphlp_setEventDateTimeBlockToNow(vscpEvent* pEvent)
{
    return vscp_setEventDateTimeBlockToNow(pEvent) ? VSCP_ERROR_SUCCESS
                                                   : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_setEventDateTimeBlockEx( vscpEventEx *pEventEx )
    \briefSet date/time stamp for Ex event.
*/

extern "C" int
vscphlp_setEventExDateTimeBlockToNow(vscpEventEx* pEventEx)
{
    return vscp_setEventExDateTimeBlockToNow(pEventEx) ? VSCP_ERROR_SUCCESS
                                                       : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_copyVSCPEvent( vscpEvent *pEventTo,
                                    const vscpEvent *pEventFrom )
    \brief Copy VSCP event.
*/

extern "C" int
vscphlp_copyVSCPEvent(vscpEvent* pEventTo, const vscpEvent* pEventFrom)
{
    return vscp_copyEvent(pEventTo, pEventFrom) ? VSCP_ERROR_SUCCESS
                                                : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_writeVscpDataToString( const vscpEvent *pEvent,
                                                char *pstr,
                                                size_t len,
                                                int bUseHtmlBreak  )
    \brief Write VSCP data in readable form to a (multi line) string.
*/

extern "C" int
vscphlp_writeVscpDataToString(char* pStr,
                              const vscpEvent* pEvent,
                              size_t len,
                              int bUseHtmlBreak)
{
    std::string str;
    bool rv = vscp_writeDataToString(str, pEvent, bUseHtmlBreak ? true : false);
    memset(pStr, 0, len);
#ifdef WIN32
    strncpy(pStr, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(pStr, str.c_str(), std::min(strlen(str.c_str()), len));
#endif
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_writeVscpDataWithSizeToString( const unsigned short
   sizeData, const unsigned char *pData, char *pStr, size_t len, int
   bUseHtmlBreak, int bBreak ) \brief Write VSCP data given with size in
   readable form to a (multi line) string.
*/

extern "C" int
vscphlp_writeVscpDataWithSizeToString(char* pStr,
                                      const unsigned char* pData,
                                      const unsigned short sizeData,
                                      size_t len,
                                      int bUseHtmlBreak,
                                      int bBreak)
{
    std::string str;
    bool rv = vscp_writeDataWithSizeToString(str,
                                             pData,
                                             sizeData,
                                             bUseHtmlBreak ? true : false,
                                             bBreak ? true : false);
    memset(pStr, 0, len);
#ifdef WIN32
    strncpy(pStr, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(pStr, str.c_str(), std::min(strlen(str.c_str()), len));
#endif
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_getVscpDataFromString( vscpEvent *pEvent,
                                            const std::string& str )
    \brief Set data in VSCP event from a string.
*/

extern "C" int
vscphlp_setVscpDataFromString(vscpEvent* pEvent, const char* pstr)
{
    std::string str = std::string(pstr);
    return vscp_setEventDataFromString(pEvent, str) ? VSCP_ERROR_SUCCESS
                                                    : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_getVscpDataAttayFromString( vscpEvent *pEvent,
                                                     unsigned short *psizeData,
                                                     const char *pstr )
    \brief Set data in VSCP event from a string.
*/

extern "C" int
vscphlp_setVscpDataArrayFromString(unsigned char* pData,
                                   unsigned short* psizeData,
                                   const char* pstr)
{
    std::string str = std::string(pstr);
    return vscp_setDataArrayFromString(pData, psizeData, str)
             ? VSCP_ERROR_SUCCESS
             : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getVscpDataFromString
//
// Same as vscphlp_setVscpDataFromString (the name the header has used).
//

extern "C" int
vscphlp_getVscpDataFromString(vscpEvent* pEvent, const char* pstr)
{
    if ((NULL == pEvent) || (NULL == pstr)) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    return vscp_setEventDataFromString(pEvent, std::string(pstr)) ? VSCP_ERROR_SUCCESS
                                                                 : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getVscpDataArrayFromString
//
// Same as vscphlp_setVscpDataArrayFromString. pData must hold 512 bytes.
//

extern "C" int
vscphlp_getVscpDataArrayFromString(unsigned char* pData,
                                   unsigned short* psizeData,
                                   const char* pstr)
{
    if ((NULL == pData) || (NULL == psizeData) || (NULL == pstr)) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    return vscp_setDataArrayFromString(pData, psizeData, std::string(pstr)) ? VSCP_ERROR_SUCCESS
                                                                           : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_setEventToNow / vscphlp_setEventExToNow
//
// Set the date/time block of an event to now (UTC) and the timestamp.
//

extern "C" int
vscphlp_setEventToNow(vscpEvent* pEvent)
{
    if (NULL == pEvent) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    return vscp_setEventToNow(pEvent) ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

extern "C" int
vscphlp_setEventExToNow(vscpEventEx* pEventEx)
{
    if (NULL == pEventEx) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    return vscp_setEventExToNow(pEventEx) ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getEncryptionCodeFromToken
//
// "" is no encryption (0); "AES128", "AES192", "AES256" (any case) are 1-3.
// Other tokens give VSCP_ERROR_PARAMETER.
//

extern "C" int
vscphlp_getEncryptionCodeFromToken(const char* pToken, int* pEncryptionCode)
{
    if ((NULL == pToken) || (NULL == pEncryptionCode)) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    std::string token(pToken);
    vscp_trim(token);
    int code = vscp_getEncryptionCodeFromToken(token);
    if ((VSCP_ENCRYPTION_NONE == code) && !token.empty()) {
        return VSCP_ERROR_PARAMETER;
    }
    *pEncryptionCode = code;
    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getEncryptionTokenFromCode
//

extern "C" int
vscphlp_getEncryptionTokenFromCode(int nEncryptionCode, char* pEncryptionToken, size_t len)
{
    if (NULL == pEncryptionToken) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    if ((nEncryptionCode < VSCP_ENCRYPTION_NONE) || (nEncryptionCode > VSCP_ENCRYPTION_AES256)) {
        return VSCP_ERROR_PARAMETER;
    }
    std::string token;
    vscp_getEncryptionTokenFromCode(static_cast<uint8_t>(nEncryptionCode), token);
    if (token.length() >= len) {
        if (len) {
            pEncryptionToken[0] = '\0';
        }
        return VSCP_ERROR_BUFFER_TO_SMALL;
    }
    memcpy(pEncryptionToken, token.c_str(), token.length() + 1);
    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_encryptVscpUdpFrame / vscphlp_decryptVscpUdpFrame
//
// Legacy (version 0) frame encryption: the first byte (packet type) is kept
// with the algorithm in its low nibble, the rest is AES-CBC encrypted with
// PKCS#7 padding and the 16-byte IV is appended. output must hold len + 32
// bytes. The encrypted frame is 1 + 16 * ((len - 1) / 16 + 1) + 16 bytes.
//

extern "C" int
vscphlp_encryptVscpUdpFrame(unsigned char* output,
                            unsigned char* input,
                            size_t len,
                            const unsigned char* key,
                            const unsigned char* iv,
                            unsigned char nAlgorithm)
{
    if ((NULL == output) || (NULL == input) || (NULL == key)) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    if (len < 1) {
        return VSCP_ERROR_PARAMETER;
    }
    return (0 != vscp_encryptFrame(output, input, len, key, iv, nAlgorithm)) ? VSCP_ERROR_SUCCESS
                                                                            : VSCP_ERROR_ERROR;
}

extern "C" int
vscphlp_decryptVscpUdpFrame(unsigned char* output,
                            unsigned char* input,
                            size_t len,
                            const unsigned char* key,
                            const unsigned char* iv,
                            unsigned char nAlgorithm)
{
    if ((NULL == output) || (NULL == input) || (NULL == key)) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    if (len < 1) {
        return VSCP_ERROR_PARAMETER;
    }
    return vscp_decryptFrame(output, input, len, key, iv, nAlgorithm) ? VSCP_ERROR_SUCCESS
                                                                     : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getUDpFrameSizeFromEvent / Ex
//
// Size of the (unencrypted) frame for an event; 0 for an invalid event.
//

extern "C" size_t
vscphlp_getUDpFrameSizeFromEvent(vscpEvent* pEvent)
{
    return (NULL == pEvent) ? 0 : vscp_getFrameSizeFromEvent(pEvent);
}

extern "C" size_t
vscphlp_getUDpFrameSizeFromEventEx(vscpEventEx* pEventEx)
{
    return (NULL == pEventEx) ? 0 : vscp_getFrameSizeFromEventEx(pEventEx);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_writeEventToUdpFrame / Ex
//
// Write an event to a frame buffer of at least
// vscphlp_getUDpFrameSizeFromEvent() bytes. The low nibble of pkttype is the
// encryption (0 = none); the high nibble of the first byte is set to the
// event frame type.
//

extern "C" int
vscphlp_writeEventToUdpFrame(unsigned char* frame, size_t len, unsigned char pkttype, const vscpEvent* pEvent)
{
    if ((NULL == frame) || (NULL == pEvent)) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    return vscp_writeEventToFrame(frame, len, pkttype, pEvent) ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

extern "C" int
vscphlp_writeEventExToUdpFrame(unsigned char* frame,
                               size_t len,
                               unsigned char pkttype,
                               const vscpEventEx* pEventEx)
{
    if ((NULL == frame) || (NULL == pEventEx)) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    return vscp_writeEventExToFrame(frame, len, pkttype, pEventEx) ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_writeVscpEventToString( vscpEvent *pEvent,
                                            char *p )
    \brief Write VSCP data to a string.
*/

extern "C" int
vscphlp_writeVscpEventToString(vscpEvent* pEvent, char* p, size_t len)
{
    bool rv;

    std::string str;
    ;
    if ((rv = vscp_convertEventToString(str, pEvent))) {
        memset(p, 0, len);
#ifdef WIN32
        strncpy(p, str.c_str(), min(strlen(str.c_str()), len));
#else
        strncpy(p, str.c_str(), std::min(strlen(str.c_str()), len));
#endif
    }
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_convertEventToString( vscpEvent *pEvent,
                                            char *p )
    \brief Write VSCP data to a string.
*/

extern "C" int
vscphlp_convertEventToString(vscpEvent* pEvent, char* p, size_t len)
{
    bool rv;

    std::string str;
    ;
    if ((rv = vscp_convertEventToString(str, pEvent))) {
        memset(p, 0, len);
#ifdef WIN32
        strncpy(p, str.c_str(), min(strlen(str.c_str()), len));
#else
        strncpy(p, str.c_str(), std::min(strlen(str.c_str()), len));
#endif
    }
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_writeVscpEventExToString( vscpEventEx *pEvent,
                                                char *p )
    \brief Write VSCP data to a string.
*/

extern "C" int
vscphlp_writeVscpEventExToString(vscpEventEx* pEvent, char* p, size_t len)
{
    bool rv;

    std::string str;
    if ((rv = vscp_convertEventExToString(str, pEvent))) {
        memset(p, 0, len);
#ifdef WIN32
        strncpy(p, str.c_str(), min(strlen(str.c_str()), len));
#else
        strncpy(p, str.c_str(), std::min(strlen(str.c_str()), len));
#endif
    }
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_convertEventExToString( vscpEventEx *pEvent,
                                                char *p )
    \brief Write VSCP data to a string.
*/

extern "C" int
vscphlp_convertEventExToString(vscpEventEx* pEvent, char* p, size_t len)
{
    bool rv;

    std::string str;
    if ((rv = vscp_convertEventExToString(str, pEvent))) {
        memset(p, 0, len);
#ifdef WIN32
        strncpy(p, str.c_str(), min(strlen(str.c_str()), len));
#else
        strncpy(p, str.c_str(), std::min(strlen(str.c_str()), len));
#endif
    }
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_getVscpEventFromString( vscpEvent *pEvent,
                                            const char *p )
    \brief Get VSCP event from string.
*/

extern "C" int
vscphlp_setVscpEventFromString(vscpEvent* pEvent, const char* p)
{
    std::string str = std::string(p);
    return vscp_convertStringToEvent(pEvent, str) ? VSCP_ERROR_SUCCESS
                                                  : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_convertStringToEvent( vscpEvent *pEvent,
                                            const char *p )
    \brief Get VSCP event from string.
*/

extern "C" int
vscphlp_convertStringToEvent(vscpEvent* pEvent, const char* p)
{
    std::string str = std::string(p);
    return vscp_convertStringToEvent(pEvent, str) ? VSCP_ERROR_SUCCESS
                                                  : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_setVscpEventExFromString( vscpEventEx *pEvent,
                                            const char *p )
    \brief Get VSCP event from string.
*/

extern "C" int
vscphlp_setVscpEventExFromString(vscpEventEx* pEvent, const char* p)
{
    std::string str = std::string(p);
    return vscp_convertStringToEventEx(pEvent, str) ? VSCP_ERROR_SUCCESS
                                                    : VSCP_ERROR_ERROR;
}

/*!
    \fn int vscphlp_convertStringToEventEx( vscpEventEx *pEvent,
                                            const char *p )
    \brief Get VSCP event from string.
*/

extern "C" int
vscphlp_convertStringToEventEx(vscpEventEx* pEventEx, const char* p)
{
    std::string str = std::string(p);
    return vscp_convertStringToEventEx(pEventEx, str) ? VSCP_ERROR_SUCCESS
                                                      : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertJSONToEvent
//
// Parse an event in JSON format, as vscphlp_convertEventToJSON writes it.
//

extern "C" int
vscphlp_convertJSONToEvent(vscpEvent* pEvent, const char* p)
{
    if ((NULL == pEvent) || (NULL == p)) {
        return VSCP_ERROR_INVALID_POINTER;
    }

    std::string str = std::string(p);
    return vscp_convertJSONToEvent(pEvent, str) ? VSCP_ERROR_SUCCESS
                                              : VSCP_ERROR_PARSING;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertJSONToEventEx
//
// Parse an event in JSON format, as vscphlp_convertEventExToJSON writes it.
//

extern "C" int
vscphlp_convertJSONToEventEx(vscpEventEx* pEventEx, const char* p)
{
    if ((NULL == pEventEx) || (NULL == p)) {
        return VSCP_ERROR_INVALID_POINTER;
    }

    std::string str = std::string(p);
    return vscp_convertJSONToEventEx(pEventEx, str) ? VSCP_ERROR_SUCCESS
                                              : VSCP_ERROR_PARSING;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertXMLToEvent
//
// Parse an event in XML format, as vscphlp_convertEventToXML writes it.
//

extern "C" int
vscphlp_convertXMLToEvent(vscpEvent* pEvent, const char* p)
{
    if ((NULL == pEvent) || (NULL == p)) {
        return VSCP_ERROR_INVALID_POINTER;
    }

    std::string str = std::string(p);
    return vscp_convertXMLToEvent(pEvent, str) ? VSCP_ERROR_SUCCESS
                                              : VSCP_ERROR_PARSING;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertXMLToEventEx
//
// Parse an event in XML format, as vscphlp_convertEventExToXML writes it.
//

extern "C" int
vscphlp_convertXMLToEventEx(vscpEventEx* pEventEx, const char* p)
{
    if ((NULL == pEventEx) || (NULL == p)) {
        return VSCP_ERROR_INVALID_POINTER;
    }

    std::string str = std::string(p);
    return vscp_convertXMLToEventEx(pEventEx, str) ? VSCP_ERROR_SUCCESS
                                              : VSCP_ERROR_PARSING;
}

// * * * * *    D A T A C O D I N G   * * * * *

///////////////////////////////////////////////////////////////////////////////
//
//


extern "C" unsigned char
vscphlp_getMeasurementDataCoding(const vscpEvent* pEvent)
{
    return vscp_getMeasurementDataCoding(pEvent);
}

///////////////////////////////////////////////////////////////////////////////
//
//


extern "C" unsigned long long
vscphlp_getDataCodingBitArray(const unsigned char* pCode, int size)
{
    return vscp_getDataCodingBitArray(pCode, size);
}

///////////////////////////////////////////////////////////////////////////////
//
//


extern "C" unsigned long long
vscphlp_getDataCodingInteger(const unsigned char* pCode, int size)
{
    return vscp_getDataCodingInteger(pCode, size);
}

///////////////////////////////////////////////////////////////////////////////
//
//


extern "C" double
vscphlp_getDataCodingNormalizedInteger(const unsigned char* pCode, int size)
{
    return vscp_getDataCodingNormalizedInteger(pCode, size);
}

///////////////////////////////////////////////////////////////////////////////
//
//

extern "C" int
vscphlp_getDataCodingString(const unsigned char* pCode,
                            unsigned char dataLength,
                            char* strResult,
                            size_t len)
{
    std::string str;

    if (NULL == pCode) {
        return VSCP_ERROR_ERROR;
    }
    if (NULL == strResult) {
        return VSCP_ERROR_ERROR;
    }

    bool rv = vscp_getDataCodingString(str, pCode, dataLength);
    memset(strResult, 0, len);
#ifdef WIN32
    strncpy(strResult, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(strResult, str.c_str(), std::min(strlen(str.c_str()), len));
#endif
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
//
//


extern "C" int
vscphlp_getVSCPMeasurementAsString(const vscpEvent* pEvent,
                                   char* pResult,
                                   size_t len)
{
    std::string str;

    if (NULL == pEvent)
        return VSCP_ERROR_ERROR;

    bool rv = vscp_getMeasurementAsString(str, pEvent);
    memset(pResult, 0, len);
#ifdef WIN32
    strncpy(pResult, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(pResult, str.c_str(), std::min(strlen(str.c_str()), len));
#endif
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
//
//

extern "C" int
vscphlp_getVSCPMeasurementAsDouble(const vscpEvent* pEvent, double* pvalue)
{
    std::string str;

    if (NULL == pEvent)
        return VSCP_ERROR_ERROR;

    return vscp_getMeasurementAsDouble(pvalue, pEvent) ? VSCP_ERROR_SUCCESS
                                                       : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
//
//

extern "C" int
vscphlp_getVSCPMeasurementFloat64AsString(const vscpEvent* pEvent,
                                          char* pStrResult,
                                          size_t len)
{
    std::string str;

    if (NULL == pEvent)
        return VSCP_ERROR_ERROR;

    bool rv = vscp_getMeasurementFloat64AsString(str, pEvent);
    memset(pStrResult, 0, len);
#ifdef WIN32
    strncpy(pStrResult, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(pStrResult, str.c_str(), std::min(strlen(str.c_str()), len));
#endif
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// Measurement unit conversion (compiled unit table)
//

extern "C" int
vscphlp_convertMeasurementUnit(unsigned short vscp_type,
                               unsigned char from_unit,
                               unsigned char to_unit,
                               double value,
                               double* presult)
{
    return vscp_convertMeasurementUnit(presult, vscp_type, from_unit, to_unit, value);
}

// Copy a string to a caller buffer (NULL buffer: not wanted)
static int
copyUnitString(const std::string& str, char* buf, size_t len)
{
    if (NULL == buf) {
        return VSCP_ERROR_SUCCESS;
    }
    if ((0 == len) || (str.length() >= len)) {
        if (len) {
            buf[0] = '\0';
        }
        return VSCP_ERROR_BUFFER_TO_SMALL;
    }
    memcpy(buf, str.c_str(), str.length() + 1);
    return VSCP_ERROR_SUCCESS;
}

extern "C" int
vscphlp_getMeasurementUnitInfo(unsigned short vscp_type,
                               unsigned char unit,
                               char* name,
                               size_t len_name,
                               char* symbol_ascii,
                               size_t len_symbol_ascii,
                               char* symbol_utf8,
                               size_t len_symbol_utf8,
                               int* pconvertible)
{
    std::string strName, strAscii, strUtf8;
    bool convertible = false;
    int rv = vscp_getMeasurementUnitInfo(vscp_type, unit, strName, strAscii, strUtf8, &convertible);
    if (VSCP_ERROR_SUCCESS != rv) {
        return rv;
    }
    if (NULL != pconvertible) {
        *pconvertible = convertible ? 1 : 0;
    }
    int rv1 = copyUnitString(strName, name, len_name);
    int rv2 = copyUnitString(strAscii, symbol_ascii, len_symbol_ascii);
    int rv3 = copyUnitString(strUtf8, symbol_utf8, len_symbol_utf8);
    if (VSCP_ERROR_SUCCESS != rv1) return rv1;
    if (VSCP_ERROR_SUCCESS != rv2) return rv2;
    return rv3;
}

extern "C" int
vscphlp_convertMeasurement(const vscpEvent* pEvent, unsigned char to_unit, double* presult)
{
    return vscp_convertMeasurement(presult, pEvent, to_unit);
}

extern "C" int
vscphlp_convertMeasurementEx(const vscpEventEx* pEventEx, unsigned char to_unit, double* presult)
{
    return vscp_convertMeasurementEx(presult, pEventEx, to_unit);
}

///////////////////////////////////////////////////////////////////////////////
// Measurement unit conversion (expressions loaded at runtime)
//
// One set of units for the library. A load replaces it as a whole, so a
// conversion running at the same time uses either the old or the new set.
//

static std::mutex g_unitExpressionsMutex;
static std::shared_ptr<const CVscpUnitExpressions> g_unitExpressions;

extern "C" int
vscphlp_evalUnitExpression(const char* expr, double value, double* presult)
{
    if (NULL == expr) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    return vscp_evalUnitExpression(presult, expr, value);
}

static int
installUnitExpressions(const std::function<int(CVscpUnitExpressions&)>& load)
{
    auto units = std::make_shared<CVscpUnitExpressions>();
    int rv     = load(*units);
    if (VSCP_ERROR_SUCCESS != rv) {
        return rv;
    }
    std::lock_guard<std::mutex> lock(g_unitExpressionsMutex);
    g_unitExpressions = units;
    return VSCP_ERROR_SUCCESS;
}

extern "C" int
vscphlp_loadUnitExpressions(const char* path)
{
    if (NULL == path) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    std::string strPath(path);
    return installUnitExpressions([&](CVscpUnitExpressions& u) { return u.loadFile(strPath); });
}

extern "C" int
vscphlp_loadUnitExpressionsFromString(const char* json)
{
    if (NULL == json) {
        return VSCP_ERROR_INVALID_POINTER;
    }
    std::string strJson(json);
    return installUnitExpressions([&](CVscpUnitExpressions& u) { return u.loadString(strJson); });
}

extern "C" int
vscphlp_convertMeasurementUnitExpr(unsigned short vscp_type,
                                   unsigned char from_unit,
                                   unsigned char to_unit,
                                   double value,
                                   double* presult)
{
    std::shared_ptr<const CVscpUnitExpressions> units;
    {
        std::lock_guard<std::mutex> lock(g_unitExpressionsMutex);
        units = g_unitExpressions;
    }
    if (!units) {
        return VSCP_ERROR_INIT_MISSING; // vscphlp_loadUnitExpressions() first
    }
    return units->convert(presult, vscp_type, from_unit, to_unit, value);
}

///////////////////////////////////////////////////////////////////////////////
//
//

extern "C" int
vscphlp_convertFloatToNormalizedEventData(unsigned char* pdata,
                                          unsigned short* psize,
                                          double value,
                                          unsigned char unit,
                                          unsigned char sensoridx)
{
    std::string str;

    if (NULL == pdata)
        return VSCP_ERROR_ERROR;

    bool rv = vscp_convertFloatToNormalizedEventData(
      pdata, psize, value, unit, sensoridx);
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
//
//

extern "C" int
vscphlp_convertFloatToFloatEventData(unsigned char* pdata,
                                     unsigned short* psize,
                                     float value,
                                     unsigned char unit,
                                     unsigned char sensoridx)
{
    std::string str;

    if (NULL == pdata)
        return VSCP_ERROR_ERROR;

    bool rv =
      vscp_convertFloatToFloatEventData(pdata, psize, value, unit, sensoridx);
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertIntegerToNormalizedEventData
//

extern "C" int
vscphlp_convertIntegerToNormalizedEventData(unsigned char* pdata,
                                            unsigned short* psize,
                                            unsigned long long val64,
                                            unsigned char unit,
                                            unsigned char sensoridx)
{
    std::string str;

    if (NULL == pdata)
        return VSCP_ERROR_ERROR;
    if (NULL == psize)
        return VSCP_ERROR_ERROR;

    bool rv = vscp_convertIntegerToNormalizedEventData(
      pdata, psize, val64, unit, sensoridx);
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_makeFloatMeasurementEvent
//

extern "C" int
vscphlp_makeFloatMeasurementEvent(vscpEvent* pEvent,
                                  float value,
                                  unsigned char unit,
                                  unsigned char sensoridx)
{
    std::string str;

    if (NULL == pEvent) {
        return VSCP_ERROR_ERROR;
    }

    bool rv = vscp_makeFloatMeasurementEvent(pEvent, value, unit, sensoridx);
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_makeFloatMeasurementEventEx
//

extern "C" int
vscphlp_makeFloatMeasurementEventEx(vscpEventEx* pEventEx,
                                    float value,
                                    unsigned char unit,
                                    unsigned char sensoridx)
{
    if (NULL == pEventEx) {
        return VSCP_ERROR_ERROR;
    }

    bool rv =
      vscp_makeFloatMeasurementEventEx(pEventEx, value, unit, sensoridx);
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_makeFloatMeasurementEvent
//

extern "C" int
vscphlp_makeStringMeasurementEvent(vscpEvent* pEvent,
                                   float value,
                                   unsigned char unit,
                                   unsigned char sensoridx)
{
    if (NULL == pEvent) {
        return VSCP_ERROR_ERROR;
    }

    bool rv = vscp_makeStringMeasurementEvent(pEvent, value, unit, sensoridx);
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_makeFloatMeasurementEvent
//

extern "C" int
vscphlp_makeStringMeasurementEventEx(vscpEventEx* pEventEx,
                                     float value,
                                     unsigned char unit,
                                     unsigned char sensoridx)
{
    if (NULL == pEventEx) {
        return VSCP_ERROR_ERROR;
    }

    bool rv =
      vscp_makeStringMeasurementEventEx(pEventEx, value, unit, sensoridx);
    return rv ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getMeasurementAsFloat
//

extern "C" int
vscphlp_getMeasurementAsFloat(const unsigned char* pNorm,
                              unsigned char length,
                              float* pResult)
{
    if (NULL == pNorm) {
        return VSCP_ERROR_ERROR;
    }

    if (NULL == pResult) {
        return VSCP_ERROR_ERROR;
    }

    *pResult = vscp_getMeasurementAsFloat(pNorm, length);
    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscp_getMeasurementUnit
//

extern "C" int
vscphlp_getMeasurementUnit(const vscpEvent* pEvent)
{
    return vscp_getMeasurementUnit(pEvent);
}

///////////////////////////////////////////////////////////////////////////////
// vscp_getMeasurementSensorIndex
//

extern "C" int
vscphlp_getMeasurementSensorIndex(const vscpEvent* pEvent)
{
    return vscp_getMeasurementSensorIndex(pEvent);
}

// Misspelled name, kept for old callers
extern "C" int
vscphlp_getMeasuremenSensorIndex(const vscpEvent* pEvent)
{
    return vscp_getMeasurementSensorIndex(pEvent);
}

///////////////////////////////////////////////////////////////////////////////
// vscp_getMeasurementZone
//

extern "C" int
vscphlp_getMeasurementZone(const vscpEvent* pEvent)
{
    return vscp_getMeasurementZone(pEvent);
}

///////////////////////////////////////////////////////////////////////////////
// vscp_getMeasurementSubZone
//

extern "C" int
vscphlp_getMeasurementSubZone(const vscpEvent* pEvent)
{
    return vscp_getMeasurementSubZone(pEvent);
}

///////////////////////////////////////////////////////////////////////////////
// vscp_isMeasurement
//

extern "C" int
vscphlp_isMeasurement(const vscpEvent* pEvent)
{
    return vscp_isMeasurement(pEvent) ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertEventToJSON
//

extern "C" int
vscphlp_convertEventToJSON(vscpEvent* pEvent, char* p, size_t len)
{
    std::string str;

    // Do the conversion
    vscp_convertEventToJSON(str, pEvent);

    // Check if there is room for the JSON string
    if (len <= strlen(str.c_str()))
        return VSCP_ERROR_BUFFER_TO_SMALL;

    // Copy in JSON string
    memset(p, 0, len);
#ifdef WIN32
    strncpy(p, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(p, str.c_str(), std::min(strlen(str.c_str()), len));
#endif

    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertEventExToJSON
//

extern "C" int
vscphlp_convertEventExToJSON(vscpEventEx* pEventEx, char* p, size_t len)
{
    std::string str;

    // Do the conversion
    vscp_convertEventExToJSON(str, pEventEx);

    // Check if there is room for the JSON string
    if (len <= strlen(str.c_str()))
        return VSCP_ERROR_BUFFER_TO_SMALL;

    // Copy in JSON string
    memset(p, 0, len);
#ifdef WIN32
    strncpy(p, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(p, str.c_str(), std::min(strlen(str.c_str()), len));
#endif

    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertEventToXML
//

extern "C" int
vscphlp_convertEventToXML(vscpEvent* pEvent, char* p, size_t len)
{
    std::string str;

    // Do the conversion
    vscp_convertEventToXML(str, pEvent);

    // Check if there is room for the XML string
    if (len <= strlen(str.c_str()))
        return VSCP_ERROR_BUFFER_TO_SMALL;

    // Copy in XML string
    memset(p, 0, len);
#ifdef WIN32
    strncpy(p, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(p, str.c_str(), std::min(strlen(str.c_str()), len));
#endif

    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertEventExToXML
//

extern "C" int
vscphlp_convertEventExToXML(vscpEventEx* pEventEx, char* p, size_t len)
{
    std::string str;

    // Do the conversion
    vscp_convertEventExToXML(str, pEventEx);

    // Check if there is room for the XML string
    if (len <= strlen(str.c_str()))
        return VSCP_ERROR_BUFFER_TO_SMALL;

    // Copy in XML string
    memset(p, 0, len);
#ifdef WIN32
    strncpy(p, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(p, str.c_str(), std::min(strlen(str.c_str()), len));
#endif

    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertEventToHTML
//

extern "C" int
vscphlp_convertEventToHTML(vscpEvent* pEvent, char* p, size_t len)
{
    std::string str;

    // Do the conversion
    vscp_convertEventToHTML(str, pEvent);

    // Check if there is room for the HTML string
    if (len <= strlen(str.c_str()))
        return VSCP_ERROR_BUFFER_TO_SMALL;

    // Copy in HTML string
    memset(p, 0, len);
#ifdef WIN32
    strncpy(p, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(p, str.c_str(), std::min(strlen(str.c_str()), len));
#endif

    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertEventExToHTML
//

extern "C" int
vscphlp_convertEventExToHTML(vscpEventEx* pEventEx, char* p, size_t len)
{
    std::string str;

    // Do the conversion
    vscp_convertEventExToHTML(str, pEventEx);

    // Check if there is room for the HTML string
    if (len <= strlen(str.c_str()))
        return VSCP_ERROR_BUFFER_TO_SMALL;

    // Copy in HTML string
    memset(p, 0, len);
#ifdef WIN32
    strncpy(p, str.c_str(), min(strlen(str.c_str()), len));
#else
    strncpy(p, str.c_str(), std::min(strlen(str.c_str()), len));
#endif

    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertLevel1MeasurementToLevel2Double
//

extern "C" int
vscphlp_convertLevel1MeasurementToLevel2Double(vscpEvent* pEventLevel1)
{
    return (vscp_convertLevel1MeasurementToLevel2Double(pEventLevel1)
              ? VSCP_ERROR_SUCCESS
              : VSCP_ERROR_ERROR);
}

// Misspelled name, kept for old callers
extern "C" int
vscphlp_convertLevel1MeasuremenToLevel2Double(vscpEvent* pEventLevel1)
{
    return vscphlp_convertLevel1MeasurementToLevel2Double(pEventLevel1);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertLevel1MeasurementToLevel2DoubleEx
//

extern "C" int
vscphlp_convertLevel1MeasurementToLevel2DoubleEx(vscpEventEx* pEventEx)
{
    return (vscp_convertLevel1MeasurementToLevel2DoubleEx(pEventEx)
              ? VSCP_ERROR_SUCCESS
              : VSCP_ERROR_ERROR);
}

// Misspelled name, kept for old callers
extern "C" int
vscphlp_convertLevel1MeasuremenToLevel2DoubleEx(vscpEventEx* pEventEx)
{
    return vscphlp_convertLevel1MeasurementToLevel2DoubleEx(pEventEx);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertLevel1MeasurementToLevel2String
//

extern "C" int
vscphlp_convertLevel1MeasurementToLevel2String(vscpEvent* pEventLevel1)
{
    return (vscp_convertLevel1MeasurementToLevel2String(pEventLevel1)
              ? VSCP_ERROR_SUCCESS
              : VSCP_ERROR_ERROR);
}

// Misspelled name, kept for old callers
extern "C" int
vscphlp_convertLevel1MeasuremenToLevel2String(vscpEvent* pEventLevel1)
{
    return vscphlp_convertLevel1MeasurementToLevel2String(pEventLevel1);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_convertLevel1MeasurementToLevel2StringEx
//

extern "C" int
vscphlp_convertLevel1MeasurementToLevel2StringEx(vscpEventEx* pEventEx)
{
    return (vscp_convertLevel1MeasurementToLevel2StringEx(pEventEx)
              ? VSCP_ERROR_SUCCESS
              : VSCP_ERROR_ERROR);
}

// Misspelled name, kept for old callers
extern "C" int
vscphlp_convertLevel1MeasuremenToLevel2StringEx(vscpEventEx* pEventEx)
{
    return vscphlp_convertLevel1MeasurementToLevel2StringEx(pEventEx);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_makeLevel2FloatMeasurementEvent
//

extern "C" int
vscphlp_makeLevel2FloatMeasurementEvent(vscpEvent* pEvent,
                                        uint16_t type,
                                        double value,
                                        uint8_t unit,
                                        uint8_t sensoridx,
                                        uint8_t zone,
                                        uint8_t subzone)
{
    return (vscp_makeLevel2FloatMeasurementEvent(
              pEvent, type, value, unit, sensoridx, zone, subzone)
              ? VSCP_ERROR_SUCCESS
              : VSCP_ERROR_ERROR);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_makeLevel2FloatMeasurementEventEx
//

extern "C" int
vscphlp_makeLevel2FloatMeasurementEventEx(vscpEventEx* pEventEx,
                                          uint16_t type,
                                          double value,
                                          uint8_t unit,
                                          uint8_t sensoridx,
                                          uint8_t zone,
                                          uint8_t subzone)
{
    return (vscp_makeLevel2FloatMeasurementEventEx(
              pEventEx, type, value, unit, sensoridx, zone, subzone)
              ? VSCP_ERROR_SUCCESS
              : VSCP_ERROR_ERROR);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_makeLevel2StringMeasurementEvent
//

extern "C" int
vscphlp_makeLevel2StringMeasurementEvent(vscpEvent* pEvent,
                                         uint16_t type,
                                         double value,
                                         uint8_t unit,
                                         uint8_t sensoridx,
                                         uint8_t zone,
                                         uint8_t subzone)
{
    return (vscp_makeLevel2FloatMeasurementEvent(
              pEvent, type, value, unit, sensoridx, zone, subzone)
              ? VSCP_ERROR_SUCCESS
              : VSCP_ERROR_ERROR);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_makeLevel2StringMeasurementEventEx
//

extern "C" int
vscphlp_makeLevel2StringMeasurementEventEx(vscpEventEx* pEventEx,
                                           uint16_t type,
                                           double value,
                                           uint8_t unit,
                                           uint8_t sensoridx,
                                           uint8_t zone,
                                           uint8_t subzone)
{
    return (vscp_makeLevel2FloatMeasurementEventEx(
              pEventEx, type, value, unit, sensoridx, zone, subzone)
              ? VSCP_ERROR_SUCCESS
              : VSCP_ERROR_ERROR);
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getTimeString
//

extern "C" int
vscphlp_getTimeString(char* buf, size_t buf_len, time_t* t)
{
    // Check pointers
    if (NULL == buf)
        return VSCP_ERROR_PARAMETER;
    if (NULL == t)
        return VSCP_ERROR_PARAMETER;

    return vscp_getTimeString(buf, buf_len, t) ? VSCP_ERROR_SUCCESS
                                               : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getISOTimeString
//

extern "C" int
vscphlp_getISOTimeString(char* buf, size_t buf_len, time_t* t)
{
    // Check pointers
    if (NULL == buf)
        return VSCP_ERROR_PARAMETER;
    if (NULL == t)
        return VSCP_ERROR_PARAMETER;

    return vscp_getISOTimeString(buf, buf_len, t) ? VSCP_ERROR_SUCCESS
                                                  : VSCP_ERROR_ERROR;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getDateStringFromEvent
//

extern "C" int
vscphlp_getDateStringFromEvent(char* buf, size_t buf_len, vscpEvent* pEvent)
{
    // Check pointers
    if (NULL == buf)
        return VSCP_ERROR_PARAMETER;
    if (NULL == pEvent)
        return VSCP_ERROR_PARAMETER;

    std::string str;
    vscp_getDateStringFromEvent(str, pEvent);
    if (0 == str.length()) {
        return VSCP_ERROR_ERROR;
    }
#ifdef WIN32
    memcpy(buf, (const char*)str.c_str(), min(buf_len, str.length()));
#else
    memcpy(buf, (const char*)str.c_str(), std::min(buf_len, str.length()));
#endif
    return VSCP_ERROR_SUCCESS;
}

///////////////////////////////////////////////////////////////////////////////
// vscphlp_getDateStringFromEventEx
//

extern "C" int
vscphlp_getDateStringFromEventEx(char* buf,
                                 size_t buf_len,
                                 vscpEventEx* pEventEx)
{
    // Check pointers
    if (NULL == buf)
        return VSCP_ERROR_PARAMETER;
    if (NULL == pEventEx)
        return VSCP_ERROR_PARAMETER;

    std::string str;
    vscp_getDateStringFromEventEx(str, pEventEx);
    if (0 == str.length()) {
        return VSCP_ERROR_ERROR;
    }
#ifdef WIN32
    memcpy(buf, (const char*)str.c_str(), min(buf_len, str.length()));
#else
    memcpy(buf, (const char*)str.c_str(), std::min(buf_len, str.length()));
#endif
    return VSCP_ERROR_SUCCESS;
}