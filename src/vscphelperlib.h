///////////////////////////////////////////////////////////////////////////////
// vscphelperlib.h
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
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#ifndef WIN32
#define __LINUX__
#if defined(__GNUC__) || defined(__clang__)
#define HELPERLIB_API __attribute__((visibility("default")))
#else
#define HELPERLIB_API
#endif
#else
#ifdef HELPERLIB_EXPORTS
#define HELPERLIB_API __declspec(dllexport)
#else
#define HELPERLIB_API __declspec(dllimport)
#endif
#endif

#include <time.h>
#include <vscp.h>
#include <canal.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VSCPHELPER_LOG_LEVEL_TRACE 0
#define VSCPHELPER_LOG_LEVEL_DEBUG 1
#define VSCPHELPER_LOG_LEVEL_INFO 2
#define VSCPHELPER_LOG_LEVEL_WARN 3
#define VSCPHELPER_LOG_LEVEL_ERROR 4
#define VSCPHELPER_LOG_LEVEL_CRITICAL 5
#define VSCPHELPER_LOG_LEVEL_OFF 6

/* Library-wide, thread-safe logging; console means stderr.
 * Existing transport errors remain on stderr until configured. Internal
 * VSCPHLP_LOG_* calls default to stderr at ERROR and above. OFF disables a sink.
 * File logging appends and rotates at maxFileSize bytes, keeping maxFiles
 * archives (1..200000). File arguments are ignored when file logging is OFF.
 * Failed configuration retains the previous logger. No spdlog objects cross
 * the C ABI, and the application's spdlog registry/default logger is untouched.
 */
HELPERLIB_API int
vscphlp_configureLogging(int consoleLevel,
                         int fileLevel,
                         const char *filePath,
                         size_t maxFileSize,
                         size_t maxFiles);
HELPERLIB_API int
vscphlp_disableLogging(void);
HELPERLIB_API int
vscphlp_flushLogging(void);
/* Thread-local, library-owned diagnostic; valid until this thread's next
 * configure/disable/flush or logging error. Empty if that call succeeded.
 */
HELPERLIB_API const char *
vscphlp_getLastLoggingError(void);

HELPERLIB_API long 
vscphlp_newSession(void);
HELPERLIB_API void 
vscphlp_closeSession(long handle);

/* UDP and multicast clients use a separate handle family from TCP sessions.
 * A JSON "hmac-key" (64 hex digits) with "encryption" 1-3 and an explicit "key"
 * enables authenticated AES/HMAC-SHA-256 datagrams for sending and receiving;
 * unauthenticated datagrams are then discarded. "hmac-key":"" disables it.
 */
HELPERLIB_API long
vscphlp_newUdpClient(void);
HELPERLIB_API long
vscphlp_newMulticastClient(void);
HELPERLIB_API int
vscphlp_configureDatagramClient(long handle, const char *jsonConfig);
HELPERLIB_API int
vscphlp_connectDatagramClient(long handle);
HELPERLIB_API int
vscphlp_disconnectDatagramClient(long handle);
HELPERLIB_API int
vscphlp_closeDatagramClient(long handle);
HELPERLIB_API int
vscphlp_isDatagramClientConnected(long handle, int *pConnected);
HELPERLIB_API int
vscphlp_sendDatagramEventEx(long handle, const vscpEventEx *pEvent);
HELPERLIB_API int
vscphlp_receiveDatagramEventEx(long handle,
                               vscpEventEx *pEvent,
                               long timeoutMs);
HELPERLIB_API int
vscphlp_setDatagramClientFilter(long handle, const vscpEventFilter *pFilter);
HELPERLIB_API int
vscphlp_getDatagramClientCount(long handle, uint16_t *pCount);
HELPERLIB_API int
vscphlp_clearDatagramClientQueue(long handle);

HELPERLIB_API int 
vscphlp_setResponseTimeout(long handle, unsigned long timeout );
HELPERLIB_API int 
vscphlp_setAfterCommandSleep(long handle, unsigned short sleeptime );
HELPERLIB_API int
vscphlp_setKeepAlive(long handle, unsigned long idle);

#define VSCPHELPER_TLS_MODE_AUTO_SELECT 0
#define VSCPHELPER_TLS_MODE_FORCE_TLS 1
#define VSCPHELPER_TLS_MODE_FORCE_PLAIN 2

/* TLS settings are copied per session and apply to subsequent connections.
 * Optional strings may be NULL or empty. setTLSOptions forces TLS.
 */
HELPERLIB_API int
vscphlp_enableTLS(long handle, int enable);
HELPERLIB_API int
vscphlp_setTLSAutoSelect(long handle);
HELPERLIB_API int
vscphlp_setTLSMode(long handle, int mode);
HELPERLIB_API int
vscphlp_getTLSMode(long handle, int *pMode);
HELPERLIB_API int
vscphlp_setTLSOptions(long handle,
                     int verifyPeer,
                     const char *caFile,
                     const char *caPath,
                     const char *certFile,
                     const char *keyFile,
                     const char *keyPassword);

HELPERLIB_API int 
vscphlp_isConnected(const long handle);
HELPERLIB_API int 
vscphlp_doCommand( long handle, const char * cmd );
HELPERLIB_API int 
vscphlp_checkReply( long handle, int bClear );
HELPERLIB_API int 
vscphlp_clearLocalInputQueue( long handle );

/*
 * Use "stcp://host:port" for TLS, or "tcp://host:port" (or no prefix)
 * for plain TCP in auto-select mode. TLS verifies the server certificate
 * and hostname by default. When no explicit CA locations are supplied,
 * SSL_CERT_FILE (a PEM CA bundle) and SSL_CERT_DIR (PEM CA directories)
 * override the corresponding OpenSSL trust locations.
 * vscphlp_setTLSOptions configures per-session trust and client certificates.
 * Explicit TLS modes override the endpoint prefix.
 *
 * vscphlp_openInterface takes "host:port;username;password", with the
 * optional transport prefix on the host. Pass 0 for flags. Credentials
 * containing semicolons must be passed separately to vscphlp_open.
 * See docs/tls.md in the source distribution for examples.
 */
HELPERLIB_API int 
vscphlp_openInterface( long handle, const char *pInterface, unsigned long flags );
HELPERLIB_API int 
vscphlp_open( long handle, const char *pHostname, const char *pUsername, const char *pPassword );
HELPERLIB_API int 
vscphlp_close( long handle );
HELPERLIB_API int 
vscphlp_noop( long handle );

/* Negotiate binary VSCP link mode after opening/authenticating the session. */
HELPERLIB_API int
vscphlp_doCmdBinary(long handle);
HELPERLIB_API int
vscphlp_isBinaryMode(long handle, int *pBinaryMode);
/* Legacy raw frames include CRC/optional IV, but exclude the TCP prefix.
 * With binary security enabled, supply plaintext with CRC and clear
 * encryption bits; transport encryption and HMAC are automatic.
 */
HELPERLIB_API int
vscphlp_sendBinaryFrame(long handle, const unsigned char *frame, size_t frameSize);
/* On success, release *frame with vscphlp_freeBinaryFrame, not free/delete.
 * With valid output pointers, errors leave *frame == NULL and *frameSize == 0.
 * timeout is in milliseconds; partial input is retained across timeouts.
 */
HELPERLIB_API int
vscphlp_receiveBinaryFrame(long handle,
                          unsigned char **frame,
                          size_t *frameSize,
                          uint32_t timeout);
HELPERLIB_API void
vscphlp_freeBinaryFrame(unsigned char *frame);
/* AES enables strict version-1 records with HMAC-SHA-256 (128-bit tags).
 * Keys are copied per session. Configure before binary negotiation.
 * NONE with zero key lengths restores legacy framing.
 */
HELPERLIB_API int
vscphlp_setBinarySecurity(long handle,
                         int algorithm,
                         const unsigned char *key,
                         size_t keyLength,
                         const unsigned char *hmacKey,
                         size_t hmacKeyLength);
HELPERLIB_API int
vscphlp_getBinarySecurity(long handle, int *pAlgorithm);

/* Standalone authenticated inner-frame helpers. No stream prefix is written.
 * Keys must have explicit AES (16/24/32) and HMAC (32) byte lengths.
 * Output remains unchanged on failure; *outputLength is set to zero.
 */
HELPERLIB_API int
vscphlp_encryptFrameV1(unsigned char *output,
                      size_t capacity,
                      size_t *outputLength,
                      const unsigned char *input,
                      size_t inputLength,
                      const unsigned char *key,
                      size_t keyLength,
                      const unsigned char *hmacKey,
                      size_t hmacKeyLength,
                      const unsigned char *iv,
                      size_t ivLength,
                      int algorithm);
HELPERLIB_API int
vscphlp_decryptFrameV1(unsigned char *output,
                      size_t capacity,
                      size_t *outputLength,
                      const unsigned char *input,
                      size_t inputLength,
                      const unsigned char *key,
                      size_t keyLength,
                      const unsigned char *hmacKey,
                      size_t hmacKeyLength);

HELPERLIB_API int 
vscphlp_clearDaemonEventQueue( long handle );
HELPERLIB_API int 
vscphlp_sendEvent( long handle,  const vscpEvent *pEvent );
HELPERLIB_API int 
vscphlp_sendEventEx( long handle, const vscpEventEx *pEvent );
HELPERLIB_API int 
vscphlp_receiveEvent( long handle, vscpEvent *pEvent );
HELPERLIB_API int 
vscphlp_receiveEventEx( long handle, vscpEventEx *pEvent );
HELPERLIB_API int 
vscphlp_blockingReceiveEvent( long handle, vscpEvent *pEvent, unsigned long timout );
HELPERLIB_API int 
vscphlp_blockingReceiveEventEx( long handle, vscpEventEx *pEventEx, unsigned long timout );
/* Enable the single-channel text receive loop before entering RCVLOOP.
 * The server must support command replies while the receive loop is active.
 */
HELPERLIB_API int
vscphlp_setSingleChannelReceiveLoop(long handle, int enable);
HELPERLIB_API int
vscphlp_isSingleChannelReceiveLoopEnabled(long handle, int *pEnabled);
HELPERLIB_API int 
vscphlp_enterReceiveLoop(const long handle);
HELPERLIB_API int 
vscphlp_quitReceiveLoop(const long handle);
HELPERLIB_API int 
vscphlp_isDataAvailable( long handle, unsigned int *pCount );
HELPERLIB_API int 
vscphlp_getStatus( long handle, VSCPStatus *pStatus );
HELPERLIB_API int 
vscphlp_getStatistics( long handle, VSCPStatistics *pStatistics );
HELPERLIB_API int 
vscphlp_setFilter( long handle, const vscpEventFilter *pFilter );
HELPERLIB_API int 
vscphlp_getVersion( long handle,
                      unsigned char *pMajorVer,
                      unsigned char *pMinorVer,
                      unsigned char *pSubMinorVer );
/* The returned library-owned string remains valid until the library is unloaded. */
HELPERLIB_API const char *
vscphlp_getVersionString(void);
HELPERLIB_API int 
vscphlp_getDLLVersion( long handle, unsigned long *pVersion );
HELPERLIB_API int 
vscphlp_getVendorString( long handle, char *pVendorStr, size_t len  );
HELPERLIB_API int 
vscphlp_getDriverInfo( long handle, char *pDriverInfoStr, size_t len  );
HELPERLIB_API int 
vscphlp_getGUID( long handle, unsigned char *pGUID );
HELPERLIB_API int 
vscphlp_setGUID( long handle, const unsigned char *pGUID );
HELPERLIB_API int 
vscphlp_shutDownServer( long handle );
/* Old name of vscphlp_shutDownServer, kept for old callers */
HELPERLIB_API int 
vscphlp_serverShutDown( long handle );


//-------------------------------------------------------------------------
//                                Helpers
//-------------------------------------------------------------------------


HELPERLIB_API unsigned long 
vscphlp_readStringValue( const char * pStrValue );
HELPERLIB_API unsigned char 
vscphlp_getVscpPriority( const vscpEvent *pEvent );
HELPERLIB_API void 
vscphlp_setVscpPriority( vscpEvent *pEvent, unsigned char priority );
HELPERLIB_API unsigned char 
vscphlp_getVSCPheadFromCANALid( const unsigned long id );
HELPERLIB_API unsigned short 
vscphlp_getVSCPclassFromCANALid( const unsigned long id );
HELPERLIB_API unsigned short 
vscphlp_getVSCPtypeFromCANALid( const unsigned long id );
HELPERLIB_API unsigned char 
vscphlp_getVSCPnicknameFromCANALid( const unsigned long id );
HELPERLIB_API unsigned long 
vscphlp_getCANALidFromData( const unsigned char priority,
                              const unsigned short vscp_class,
                              const unsigned short vscp_type );
HELPERLIB_API unsigned long 
vscphlp_getCANALidFromEvent( const vscpEvent *pEvent );
HELPERLIB_API unsigned long 
vscphlp_getCANALidFromEventEx( const vscpEventEx *pEvent );
HELPERLIB_API unsigned short 
vscphlp_calc_crc_Event( vscpEvent *pEvent, short bSet );
HELPERLIB_API unsigned short 
vscphlp_calc_crc_EventEx( vscpEventEx *pEvent, short bSet );
HELPERLIB_API unsigned char 
vscphlp_calcCRC4GUIDArray( unsigned char *pguid );
HELPERLIB_API unsigned char 
vscphlp_calcCRC4GUIDString(const char *strguid);
HELPERLIB_API int 
vscphlp_getGuidFromString( vscpEvent *pEvent, const char * pGUID );
HELPERLIB_API int 
vscphlp_getGuidFromStringEx( vscpEventEx *pEvent, const char * pGUID );
HELPERLIB_API int 
vscphlp_getGuidFromStringToArray( uint8_t *pGUID, const char * pStr );
HELPERLIB_API int 
vscphlp_parseGuid(uint8_t* pGUID, const char* pStr);
HELPERLIB_API int 
vscphlp_writeGuidToString( const vscpEvent *pEvent, char *pStr, size_t len );
HELPERLIB_API int 
vscphlp_writeGuidToStringEx( const vscpEventEx *pEvent, char *pStr, size_t len );
HELPERLIB_API int 
vscphlp_writeGuidToString4Rows( const vscpEvent *pEvent,
                                char *strGUID,
                                size_t len );
HELPERLIB_API int 
vscphlp_writeGuidToString4RowsEx( const vscpEventEx *pEvent,
                                  char *strGUID,
                                  size_t len );
HELPERLIB_API int 
vscphlp_writeGuidArrayToString( const unsigned char *pGUID,
                                char *strGUID,
                                size_t len );
HELPERLIB_API int 
vscphlp_isGUIDEmpty( unsigned char *pGUID );
HELPERLIB_API int 
vscphlp_isSameGUID( const unsigned char *pGUID1,
                    const unsigned char *pGUID2 );
HELPERLIB_API int 
vscphlp_reverseGUID(unsigned char *pGUID);
HELPERLIB_API int 
vscphlp_convertVSCPtoEx( vscpEventEx *pEventEx,
                          const vscpEvent *pEvent );
HELPERLIB_API int 
vscphlp_convertVSCPfromEx( vscpEvent *pEvent,
                            const vscpEventEx *pEventEx );
HELPERLIB_API int 
vscphlp_newVSCPevent( vscpEvent **ppEvent );
HELPERLIB_API void 
vscphlp_deleteVSCPevent( vscpEvent *pEvent );
HELPERLIB_API void 
vscphlp_deleteVSCPevent_v2( vscpEvent **ppEvent );
HELPERLIB_API void 
vscphlp_deleteVSCPeventEx( vscpEventEx **pEventEx );
HELPERLIB_API void 
vscphlp_clearVSCPFilter( vscpEventFilter *pFilter );
HELPERLIB_API void 
vscphlp_copyVSCPFilter( vscpEventFilter *pToFilter, const vscpEventFilter *pFromFilter );
HELPERLIB_API int 
vscphlp_readFilterFromString( vscpEventFilter *pFilter, const char *strFilter );
HELPERLIB_API int 
vscphlp_readMaskFromString( vscpEventFilter *pFilter, const char *strMask );
HELPERLIB_API int 
vscphlp_writeFilterToString( vscpEventFilter *pFilter, char *strFilter );
HELPERLIB_API int 
vscphlp_writeMaskToString( vscpEventFilter *pFilter, char *strMask );
HELPERLIB_API int 
vscphlp_doLevel2Filter( const vscpEvent *pEvent,
                               const vscpEventFilter *pFilter );
HELPERLIB_API int 
vscphlp_convertCanalToEvent( vscpEvent *pvscpEvent,
                              const canalMsg *pcanalMsg,
                              unsigned char *pGUID );
HELPERLIB_API int 
vscphlp_convertCanalToEventEx( vscpEventEx *pvscpEvent,
                                const canalMsg *pcanalMsg,
                                 unsigned char *pGUID );
HELPERLIB_API int 
vscphlp_convertEventToCanal( canalMsg *pcanalMsg,
                              const vscpEvent *pvscpEvent );
HELPERLIB_API int 
vscphlp_convertEventExToCanal( canalMsg *pcanalMsg,
                                const vscpEventEx *pvscpEventEx );
HELPERLIB_API unsigned long 
vscphlp_makeTimeStamp( void );
HELPERLIB_API int 
vscphlp_setEventDateTimeBlockToNow( vscpEvent *pEvent );
HELPERLIB_API int 
vscphlp_setEventExDateTimeBlockToNow( vscpEventEx *pEventEx );
HELPERLIB_API int 
vscphlp_copyVSCPEvent( vscpEvent *pEventTo,
                        const vscpEvent *pEventFrom );
HELPERLIB_API int 
vscphlp_writeVscpDataToString( char *pstr,
                                const vscpEvent *pEvent,
                                size_t len,
                                int bUseHtmlBreak );
HELPERLIB_API int
vscphlp_writeVscpDataWithSizeToString( char *pStr,
                                          const unsigned char *pData,
                                          const unsigned short sizeData,
                                          size_t len,
                                          int bUseHtmlBreak,
                                          int bBreak );
HELPERLIB_API int 
vscphlp_getVscpDataFromString( vscpEvent *pEvent,
                                      const char *pstr );
HELPERLIB_API int 
vscphlp_getVscpDataArrayFromString( unsigned char *pData,
                                      unsigned short *psizeData,
                                      const char *pstr );
HELPERLIB_API int 
vscphlp_writeVscpEventToString( vscpEvent *pEvent, char *p, size_t len );
HELPERLIB_API int 
vscphlp_writeVscpEventExToString( vscpEventEx *pEvent, char *p, size_t len );
HELPERLIB_API int 
vscphlp_setVscpEventFromString( vscpEvent *pEvent, const char *p );
HELPERLIB_API int 
vscphlp_setVscpEventExFromString( vscpEventEx *pEvent, const char *p );
HELPERLIB_API int 
vscphlp_setVscpDataFromString( vscpEvent *pEvent, const char *pstr );
HELPERLIB_API int 
vscphlp_getVSCPMeasurementAsString( const vscpEvent *pEvent,
                                           char *pResult,
                                           size_t len );
HELPERLIB_API int 
vscphlp_setVscpDataArrayFromString( unsigned char *pData,
                                      unsigned short *psizeData,
                                      const char *pstr );

HELPERLIB_API unsigned char 
vscphlp_getMeasurementDataCoding( const vscpEvent *pEvent );
HELPERLIB_API unsigned long long 
vscphlp_getDataCodingBitArray(const unsigned char *pCode, int size );
HELPERLIB_API unsigned long long 
vscphlp_getDataCodingInteger(const unsigned char *pCode, int size );
HELPERLIB_API double 
vscphlp_getDataCodingNormalizedInteger(const unsigned char *pCode, int size );
HELPERLIB_API int 
vscphlp_getDataCodingString(const unsigned char *pData,
                              unsigned char dataLength,
                              char *strResult,
                              size_t len );
HELPERLIB_API int 
vscphlp_getVSCPMeasurementAsDouble(const vscpEvent *pEvent, double *pvalue);
HELPERLIB_API int 
vscphlp_getVSCPMeasurementFloat64AsString(const vscpEvent *pEvent,
                                            char *pStrResult,
                                            size_t len );

/*
  Measurement unit conversion (compiled unit table). All measurement
  classes use the types and units of CLASS1.MEASUREMENT.
*/
HELPERLIB_API int
vscphlp_convertMeasurementUnit(unsigned short vscp_type,
                               unsigned char from_unit,
                               unsigned char to_unit,
                               double value,
                               double *presult);
HELPERLIB_API int
vscphlp_getMeasurementUnitInfo(unsigned short vscp_type,
                               unsigned char unit,
                               char *name,
                               size_t len_name,
                               char *symbol_ascii,
                               size_t len_symbol_ascii,
                               char *symbol_utf8,
                               size_t len_symbol_utf8,
                               int *pconvertible);
HELPERLIB_API int
vscphlp_convertMeasurement(const vscpEvent *pEvent, unsigned char to_unit, double *presult);
HELPERLIB_API int
vscphlp_convertMeasurementEx(const vscpEventEx *pEventEx, unsigned char to_unit, double *presult);

/*
  Measurement unit conversion (expressions loaded at runtime from
  vscp-units.json or vscp-hashtypeevents.json).
*/
HELPERLIB_API int
vscphlp_evalUnitExpression(const char *expr, double value, double *presult);
HELPERLIB_API int
vscphlp_loadUnitExpressions(const char *path);
HELPERLIB_API int
vscphlp_loadUnitExpressionsFromString(const char *json);
HELPERLIB_API int
vscphlp_convertMeasurementUnitExpr(unsigned short vscp_type,
                                   unsigned char from_unit,
                                   unsigned char to_unit,
                                   double value,
                                   double *presult);
HELPERLIB_API int 
vscphlp_convertFloatToNormalizedEventData( unsigned char *pdata,
                                            unsigned short *psize,
                                            double value,
                                            unsigned char unit,
                                            unsigned char sensoridx );
HELPERLIB_API int 
vscphlp_convertFloatToFloatEventData( unsigned char *pdata,
                                        unsigned short *psize,
                                        float value,
                                        unsigned char unit,
                                        unsigned char sensoridx );
HELPERLIB_API int 
vscphlp_makeFloatMeasurementEvent( vscpEvent *pEvent,
                                    float value,
                                    unsigned char unit,
                                    unsigned char sensoridx );
HELPERLIB_API int 
vscphlp_makeFloatMeasurementEventEx( vscpEventEx *pEventEx,
                                      float value,
                                      unsigned char unit,
                                      unsigned char sensoridx );    
HELPERLIB_API int   
vscphlp_makeStringMeasurementEvent( vscpEvent *pEvent,
                                      float value,
                                      unsigned char unit,
                                      unsigned char sensoridx );
HELPERLIB_API int 
vscphlp_makeStringMeasurementEventEx( vscpEventEx *pEventEx,
                                        float value,
                                        unsigned char unit,
                                        unsigned char sensoridx );                                                                                 
HELPERLIB_API int 
vscphlp_getMeasurementAsFloat(const unsigned char *pNorm,
                                unsigned char length,
                                float *pResult );
HELPERLIB_API int 
vscphlp_getMeasurementUnit( const vscpEvent *pEvent );
HELPERLIB_API int 
vscphlp_getMeasurementSensorIndex( const vscpEvent *pEvent );
/* Misspelled name of vscphlp_getMeasurementSensorIndex, kept for old callers */
HELPERLIB_API int 
vscphlp_getMeasuremenSensorIndex( const vscpEvent *pEvent );
HELPERLIB_API int 
vscphlp_getMeasurementZone( const vscpEvent *pEvent );
HELPERLIB_API int 
vscphlp_getMeasurementSubZone( const vscpEvent *pEvent );
HELPERLIB_API int 
vscphlp_isMeasurement( const vscpEvent *pEvent );
HELPERLIB_API int 
vscphlp_convertLevel1MeasurementToLevel2Double( vscpEvent *pEventLevel1 );
/* Misspelled name, kept for old callers */
HELPERLIB_API int 
vscphlp_convertLevel1MeasuremenToLevel2Double( vscpEvent *pEventLevel1 );
HELPERLIB_API int 
vscphlp_convertLevel1MeasurementToLevel2DoubleEx( vscpEventEx *pEventEx );
/* Misspelled name, kept for old callers */
HELPERLIB_API int 
vscphlp_convertLevel1MeasuremenToLevel2DoubleEx( vscpEventEx *pEventEx );
HELPERLIB_API int 
vscphlp_convertLevel1MeasurementToLevel2String( vscpEvent *pEventLevel1 );
/* Misspelled name, kept for old callers */
HELPERLIB_API int 
vscphlp_convertLevel1MeasuremenToLevel2String( vscpEvent *pEventLevel1 );
HELPERLIB_API int 
vscphlp_convertLevel1MeasurementToLevel2StringEx( vscpEventEx *pEventEx );
/* Misspelled name, kept for old callers */
HELPERLIB_API int 
vscphlp_convertLevel1MeasuremenToLevel2StringEx( vscpEventEx *pEventEx );
HELPERLIB_API int 
vscphlp_makeLevel2FloatMeasurementEvent( vscpEvent *pEvent,
                                          uint16_t type,
                                          double value,
                                          uint8_t unit,
                                          uint8_t sensoridx,
                                          uint8_t zone,
                                          uint8_t subzone );
HELPERLIB_API int 
vscphlp_makeLevel2FloatMeasurementEventEx( vscpEventEx *pEventEx,
                                            uint16_t type,
                                            double value,
                                            uint8_t unit,
                                            uint8_t sensoridx,
                                            uint8_t zone,
                                            uint8_t subzone );
HELPERLIB_API int 
vscphlp_makeLevel2StringMeasurementEvent( vscpEvent *pEvent,
                                            uint16_t type,
                                            double value,
                                            uint8_t unit,
                                            uint8_t sensoridx,
                                            uint8_t zone,
                                            uint8_t subzone );
HELPERLIB_API int 
vscphlp_makeLevel2StringMeasurementEventEx( vscpEventEx *pEventEx,
                                              uint16_t type,
                                              double value,
                                              uint8_t unit,
                                              uint8_t sensoridx,
                                              uint8_t zone,
                                              uint8_t subzone );
HELPERLIB_API int 
vscphlp_replaceBackslash( char *pStr );
HELPERLIB_API unsigned char 
vscphlp_getVscpPriority( const vscpEvent *pEvent );
HELPERLIB_API unsigned char 
vscphlp_getVscpPriorityEx( const vscpEventEx *pEvent );
HELPERLIB_API void 
vscphlp_setVscpPriority( vscpEvent *pEvent, unsigned char priority );
HELPERLIB_API void 
vscphlp_setVscpPriorityEx( vscpEventEx *pEvent, unsigned char priority );

// Replaces vscphlp_writeVscpEventToString
HELPERLIB_API int 
vscphlp_convertEventToString( vscpEvent *pEvent, char *p, size_t len );
// Replaces vscphlp_writeVscpEventExToString
HELPERLIB_API int 
vscphlp_convertEventExToString( vscpEventEx *pEventEx, char *p, size_t len );
HELPERLIB_API int 
vscphlp_convertEventToJSON( vscpEvent *pEvent, char *p, size_t len );
HELPERLIB_API int 
vscphlp_convertEventExToJSON( vscpEventEx *pEventEx, char *p, size_t len );
HELPERLIB_API int 
vscphlp_convertEventToXML( vscpEvent *pEvent, char *p, size_t len );
HELPERLIB_API int 
vscphlp_convertEventExToXML( vscpEventEx *pEventEx, char *p, size_t len );
HELPERLIB_API int 
vscphlp_convertEventToHTML( vscpEvent *pEvent, char *p, size_t len );
HELPERLIB_API int 
vscphlp_convertEventExToHTML( vscpEventEx *pEventEx, char *p, size_t len );

// JSON and XML back to an event. For a vscpEvent the library allocates
// pdata: pass an event whose pdata is NULL, and release the data with
// vscphlp_deleteVSCPevent.
HELPERLIB_API int 
vscphlp_convertJSONToEvent( vscpEvent *pEvent, const char *p );
HELPERLIB_API int 
vscphlp_convertJSONToEventEx( vscpEventEx *pEventEx, const char *p );
HELPERLIB_API int 
vscphlp_convertXMLToEvent( vscpEvent *pEvent, const char *p );
HELPERLIB_API int 
vscphlp_convertXMLToEventEx( vscpEventEx *pEventEx, const char *p );

// Replaces vscphlp_setVscpEventFromString
HELPERLIB_API int 
vscphlp_convertStringToEvent(vscpEvent* pEvent, const char* p);
// Replaces vscphlp_setVscpEventExFromString
HELPERLIB_API int 
vscphlp_convertStringToEventEx(vscpEventEx* pEventEx, const char* p);

HELPERLIB_API int 
vscphlp_getTimeString( char *buf, size_t buf_len, time_t *t );
HELPERLIB_API int 
vscphlp_getISOTimeString( char *buf, size_t buf_len, time_t *t );

HELPERLIB_API int 
vscphlp_getDateStringFromEvent( char *buf, size_t buf_len, vscpEvent *pEvent );
HELPERLIB_API int 
vscphlp_getDateStringFromEventEx( char *buf, size_t buf_len, vscpEventEx *pEventEx );

HELPERLIB_API int 
vscphlp_setEventToNow( vscpEvent *pEvent  );
HELPERLIB_API int 
vscphlp_setEventExToNow( vscpEventEx *pEventEx );

//-------------------------------------------------------------------------
//                            UDP / Multicast / Encryption
//-------------------------------------------------------------------------

HELPERLIB_API int 
vscphlp_getEncryptionCodeFromToken( const char *pToken, 
                                    int *pEncryptionCode );
HELPERLIB_API int 
vscphlp_getEncryptionTokenFromCode( int nEncryptionCode, 
                                      char *pEncryptionToken, 
                                      size_t len );

HELPERLIB_API int 
vscphlp_encryptVscpUdpFrame( unsigned char *output,
                                unsigned char *input,
                                size_t len,
                                const unsigned char *key,
                                const unsigned char *iv,
                                unsigned char nAlgorithm );

HELPERLIB_API int 
vscphlp_decryptVscpUdpFrame( unsigned char *output,
                                unsigned char *input,
                                size_t len,
                                const unsigned char *key,
                                const unsigned char *iv,
                                unsigned char nAlgorithm );

HELPERLIB_API size_t 
vscphlp_getUDpFrameSizeFromEvent( vscpEvent *pEvent );
HELPERLIB_API size_t 
vscphlp_getUDpFrameSizeFromEventEx( vscpEventEx *pEventEx );

HELPERLIB_API int 
vscphlp_writeEventToUdpFrame( unsigned char *frame,
                                  size_t len,
                                  unsigned char pkttype,
                                  const vscpEvent *pEvent );

HELPERLIB_API int 
vscphlp_writeEventExToUdpFrame( unsigned char *frame,
                                  size_t len,
                                  unsigned char pkttype,
                                  const vscpEventEx *pEventEx );

#ifdef __cplusplus
}  // Extern "c"
#endif


/////////////////////////////////////////////////////////////////////////////////////////