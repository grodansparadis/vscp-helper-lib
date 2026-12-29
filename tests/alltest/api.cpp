// Tests for helper functions that the header declared but the library did
// not implement before: data from strings, event time, encryption tokens and
// legacy (version 0) frame writing and encryption.
//
// The MIT License (MIT)
// Copyright (c) 2000-2026 Ake Hedman, the VSCP project <info@vscp.org>

#include <string.h>

#include <vscphelperlib.h>

#include <gtest/gtest.h>

#include <vector>

TEST(DataFromString, EventAndArray)
{
  unsigned char data[512];
  unsigned short size = 0;
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_getVscpDataArrayFromString(data, &size, "1,2,0x10,255"));
  ASSERT_EQ(4, size);
  EXPECT_EQ(0x10, data[2]);
  EXPECT_EQ(255, data[3]);
  EXPECT_EQ(VSCP_ERROR_INVALID_POINTER, vscphlp_getVscpDataArrayFromString(NULL, &size, "1"));

  vscpEvent* pev = new vscpEvent;
  memset(pev, 0, sizeof(vscpEvent));
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_getVscpDataFromString(pev, "7,8,9"));
  ASSERT_EQ(3, pev->sizeData);
  ASSERT_NE(nullptr, pev->pdata);
  EXPECT_EQ(9, pev->pdata[2]);
  vscphlp_deleteVSCPevent(pev);
  EXPECT_EQ(VSCP_ERROR_INVALID_POINTER, vscphlp_getVscpDataFromString(NULL, "1"));
}

static void fillEventEx(vscpEventEx* ex)
{
  memset(ex, 0, sizeof(*ex));
  ex->head       = VSCP_PRIORITY_NORMAL;
  ex->vscp_class = 10;
  ex->vscp_type  = 6;
  ex->obid       = 77;
  ex->year       = 2026;
  ex->month      = 12;
  ex->day        = 28;
  ex->hour       = 13;
  ex->minute     = 14;
  ex->second     = 15;
  ex->timestamp  = 123456;
  for (int i = 0; i < 16; i++) {
    ex->GUID[i] = (uint8_t) (0xF0 + i);
  }
  ex->sizeData = 4;
  ex->data[0]  = 0x89;
  ex->data[1]  = 0x02;
  ex->data[2]  = 0x00;
  ex->data[3]  = 0xE6;
}

// 2026-12-28T13:14:15.123456Z
static const uint64_t EXPECTED_NS = 1798463655123456000ULL;

// JSON and XML are written in the current event format (frame version
// UNIX_NS): reading them back gives an event with timestamp_ns set. Written
// again, the datetime also has the fraction of the second, and from then on
// reading and writing gives the same text.
static const char* EXPECTED_DATETIME = "2026-12-28T13:14:15.123456000Z";

static void expectRead(const vscpEventEx& ex, const vscpEventEx& back)
{
  EXPECT_EQ(VSCP_HEADER16_FRAME_VERSION_UNIX_NS, back.head & VSCP_HEADER16_FRAME_VERSION_MASK);
  EXPECT_EQ(ex.head & 0xFF, back.head & 0xFF);
  EXPECT_EQ(EXPECTED_NS, back.timestamp_ns);
  EXPECT_EQ(ex.vscp_class, back.vscp_class);
  EXPECT_EQ(ex.vscp_type, back.vscp_type);
  EXPECT_EQ(ex.obid, back.obid);
  EXPECT_EQ(0, memcmp(ex.GUID, back.GUID, 16));
  ASSERT_EQ(ex.sizeData, back.sizeData);
  EXPECT_EQ(0, memcmp(ex.data, back.data, ex.sizeData));
}

TEST(JsonXml, EventExRoundTrip)
{
  vscpEventEx ex;
  fillEventEx(&ex);
  char text[4096], again[4096];

  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertEventExToJSON(&ex, text, sizeof(text)));
  EXPECT_NE(nullptr, strstr(text, "2026-12-28T13:14:15")) << text;
  vscpEventEx back;
  memset(&back, 0, sizeof(back));
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertJSONToEventEx(&back, text)) << text;
  expectRead(ex, back);
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertEventExToJSON(&back, text, sizeof(text)));
  EXPECT_NE(nullptr, strstr(text, EXPECTED_DATETIME)) << text; // a month late before vscp b77097bc
  memset(&back, 0, sizeof(back));
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertJSONToEventEx(&back, text));
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertEventExToJSON(&back, again, sizeof(again)));
  EXPECT_STREQ(text, again);

  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertEventExToXML(&ex, text, sizeof(text)));
  memset(&back, 0, sizeof(back));
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertXMLToEventEx(&back, text)) << text;
  expectRead(ex, back);
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertEventExToXML(&back, text, sizeof(text)));
  EXPECT_NE(nullptr, strstr(text, EXPECTED_DATETIME)) << text;
  memset(&back, 0, sizeof(back));
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertXMLToEventEx(&back, text));
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertEventExToXML(&back, again, sizeof(again)));
  EXPECT_STREQ(text, again);
}

TEST(JsonXml, EventRoundTrip)
{
  vscpEventEx ex;
  fillEventEx(&ex);
  vscpEvent ev;
  memset(&ev, 0, sizeof(ev));
  vscpEvent* pev = &ev;
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertVSCPfromEx(pev, &ex));
  char text[4096], again[4096];

  const char* formats[] = { "JSON", "XML" };
  for (const char* fmt : formats) {
    bool json = (0 == strcmp(fmt, "JSON"));
    ASSERT_EQ(VSCP_ERROR_SUCCESS, json ? vscphlp_convertEventToJSON(pev, text, sizeof(text))
                                       : vscphlp_convertEventToXML(pev, text, sizeof(text)));
    vscpEvent backEv;
    memset(&backEv, 0, sizeof(backEv));
    vscpEvent* back = &backEv;
    ASSERT_EQ(VSCP_ERROR_SUCCESS, json ? vscphlp_convertJSONToEvent(back, text)
                                       : vscphlp_convertXMLToEvent(back, text)) << text;
    vscpEventEx backEx;
    memset(&backEx, 0, sizeof(backEx));
    ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_convertVSCPtoEx(&backEx, back));
    expectRead(ex, backEx);
    ASSERT_EQ(VSCP_ERROR_SUCCESS, json ? vscphlp_convertEventToJSON(back, text, sizeof(text))
                                       : vscphlp_convertEventToXML(back, text, sizeof(text)));
    EXPECT_NE(nullptr, strstr(text, EXPECTED_DATETIME)) << text;
    vscphlp_deleteVSCPevent(back); // frees the data, not the event
    memset(back, 0, sizeof(vscpEvent));
    ASSERT_EQ(VSCP_ERROR_SUCCESS, json ? vscphlp_convertJSONToEvent(back, text)
                                       : vscphlp_convertXMLToEvent(back, text));
    ASSERT_EQ(VSCP_ERROR_SUCCESS, json ? vscphlp_convertEventToJSON(back, again, sizeof(again))
                                       : vscphlp_convertEventToXML(back, again, sizeof(again)));
    EXPECT_STREQ(text, again) << fmt;
    vscphlp_deleteVSCPevent(back);
  }
  vscphlp_deleteVSCPevent(pev);
}

TEST(JsonXml, Errors)
{
  vscpEventEx ex;
  memset(&ex, 0, sizeof(ex));
  EXPECT_EQ(VSCP_ERROR_INVALID_POINTER, vscphlp_convertJSONToEventEx(NULL, "{}"));
  EXPECT_EQ(VSCP_ERROR_INVALID_POINTER, vscphlp_convertJSONToEventEx(&ex, NULL));
  EXPECT_EQ(VSCP_ERROR_INVALID_POINTER, vscphlp_convertXMLToEvent(NULL, "<event/>"));
  EXPECT_EQ(VSCP_ERROR_PARSING, vscphlp_convertJSONToEventEx(&ex, "not json"));
  EXPECT_EQ(VSCP_ERROR_PARSING, vscphlp_convertXMLToEventEx(&ex, "not xml"));
}

TEST(EventTime, SetToNow)
{
  vscpEvent ev;
  memset(&ev, 0, sizeof(ev));
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_setEventToNow(&ev));
  EXPECT_GE(ev.year, 2024);
  EXPECT_GE(ev.month, 1);
  EXPECT_LE(ev.month, 12);
  EXPECT_GE(ev.day, 1);

  vscpEventEx ex;
  memset(&ex, 0, sizeof(ex));
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_setEventExToNow(&ex));
  EXPECT_GE(ex.year, 2024);
  EXPECT_EQ(VSCP_ERROR_INVALID_POINTER, vscphlp_setEventToNow(NULL));
  EXPECT_EQ(VSCP_ERROR_INVALID_POINTER, vscphlp_setEventExToNow(NULL));
}

TEST(EncryptionTokens, BothWays)
{
  int code = -1;
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_getEncryptionCodeFromToken("AES192", &code));
  EXPECT_EQ(2, code);
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_getEncryptionCodeFromToken(" aes256 ", &code));
  EXPECT_EQ(3, code);
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_getEncryptionCodeFromToken("", &code));
  EXPECT_EQ(0, code);
  EXPECT_EQ(VSCP_ERROR_PARAMETER, vscphlp_getEncryptionCodeFromToken("DES", &code));

  char token[16];
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_getEncryptionTokenFromCode(1, token, sizeof(token)));
  EXPECT_STREQ("AES128", token);
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_getEncryptionTokenFromCode(0, token, sizeof(token)));
  EXPECT_STREQ("", token);
  EXPECT_EQ(VSCP_ERROR_PARAMETER, vscphlp_getEncryptionTokenFromCode(4, token, sizeof(token)));
  char small[4];
  EXPECT_EQ(VSCP_ERROR_BUFFER_TO_SMALL, vscphlp_getEncryptionTokenFromCode(3, small, sizeof(small)));
}

static std::vector<unsigned char>
frameFor(const vscpEvent& ev)
{
  size_t size = vscphlp_getUDpFrameSizeFromEvent(const_cast<vscpEvent*>(&ev));
  std::vector<unsigned char> frame(size);
  EXPECT_EQ(VSCP_ERROR_SUCCESS, vscphlp_writeEventToUdpFrame(frame.data(), frame.size(), 0, &ev));
  return frame;
}

TEST(Frames, WriteEventAndEventEx)
{
  unsigned char data[] = { 1, 2, 3 };
  vscpEvent ev;
  memset(&ev, 0, sizeof(ev));
  ev.vscp_class = 10;
  ev.vscp_type  = 6;
  ev.sizeData   = sizeof(data);
  ev.pdata      = data;
  std::vector<unsigned char> frame = frameFor(ev);
  ASSERT_EQ(38u + sizeof(data), frame.size()); // Header, GUID, size, data, CRC
  EXPECT_EQ(0x10, frame[0]); // Frame type 1 (event) in the high nibble, encryption 0
  EXPECT_EQ(10, (frame[14] << 8) | frame[15]);
  EXPECT_EQ(6, (frame[16] << 8) | frame[17]);
  EXPECT_EQ(3, (frame[34] << 8) | frame[35]);
  EXPECT_EQ(3, frame[38]);

  vscpEventEx ex;
  memset(&ex, 0, sizeof(ex));
  ex.vscp_class = 10;
  ex.vscp_type  = 6;
  ex.sizeData   = sizeof(data);
  memcpy(ex.data, data, sizeof(data));
  ASSERT_EQ(frame.size(), vscphlp_getUDpFrameSizeFromEventEx(&ex));
  std::vector<unsigned char> frameEx(frame.size());
  ASSERT_EQ(VSCP_ERROR_SUCCESS, vscphlp_writeEventExToUdpFrame(frameEx.data(), frameEx.size(), 0, &ex));
  EXPECT_EQ(frame, frameEx);

  // Too small a buffer, NULL pointers
  EXPECT_NE(VSCP_ERROR_SUCCESS, vscphlp_writeEventToUdpFrame(frame.data(), 10, 0, &ev));
  EXPECT_EQ(VSCP_ERROR_INVALID_POINTER, vscphlp_writeEventToUdpFrame(NULL, 10, 0, &ev));
  EXPECT_EQ(0u, vscphlp_getUDpFrameSizeFromEvent(NULL));
}

TEST(Frames, EncryptDecryptRoundTrip)
{
  unsigned char data[] = { 0x11, 0x22, 0x33, 0x44, 0x55 };
  vscpEvent ev;
  memset(&ev, 0, sizeof(ev));
  ev.vscp_class = 20;
  ev.vscp_type  = 3;
  ev.sizeData   = sizeof(data);
  ev.pdata      = data;
  std::vector<unsigned char> frame = frameFor(ev);

  unsigned char key[32];
  unsigned char iv[16];
  for (int i = 0; i < 32; i++) {
    key[i] = (unsigned char) i;
  }
  for (int i = 0; i < 16; i++) {
    iv[i] = (unsigned char) (0xa0 + i);
  }
  for (unsigned char algorithm = 1; algorithm <= 3; algorithm++) {
    std::vector<unsigned char> encrypted(frame.size() + 32);
    ASSERT_EQ(VSCP_ERROR_SUCCESS,
              vscphlp_encryptVscpUdpFrame(encrypted.data(), frame.data(), frame.size(), key, iv, algorithm));
    EXPECT_EQ(algorithm, encrypted[0] & 0x0f);
    const size_t encryptedLen = 1 + 16 * ((frame.size() - 1) / 16 + 1) + 16;
    EXPECT_EQ(0, memcmp(encrypted.data() + encryptedLen - 16, iv, 16)) << "IV is appended";
    EXPECT_NE(0, memcmp(encrypted.data() + 1, frame.data() + 1, frame.size() - 1)) << "payload is encrypted";

    std::vector<unsigned char> decrypted(encryptedLen + 32);
    ASSERT_EQ(VSCP_ERROR_SUCCESS,
              vscphlp_decryptVscpUdpFrame(decrypted.data(), encrypted.data(), encryptedLen, key, NULL, algorithm));
    EXPECT_EQ(0, memcmp(decrypted.data() + 1, frame.data() + 1, frame.size() - 1)) << "algorithm " << int(algorithm);

    // A wrong key does not give the frame back
    unsigned char wrong[32];
    memcpy(wrong, key, 32);
    wrong[0] ^= 1;
    std::vector<unsigned char> bad(encryptedLen + 32);
    int rv = vscphlp_decryptVscpUdpFrame(bad.data(), encrypted.data(), encryptedLen, wrong, NULL, algorithm);
    EXPECT_TRUE((VSCP_ERROR_SUCCESS != rv) || (0 != memcmp(bad.data() + 1, frame.data() + 1, frame.size() - 1)));
  }
  EXPECT_EQ(VSCP_ERROR_INVALID_POINTER, vscphlp_encryptVscpUdpFrame(NULL, frame.data(), frame.size(), key, iv, 1));
  EXPECT_EQ(VSCP_ERROR_PARAMETER, vscphlp_decryptVscpUdpFrame(frame.data(), frame.data(), 0, key, iv, 1));
}
