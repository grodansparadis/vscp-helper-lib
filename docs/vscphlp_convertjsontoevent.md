

```clike
int vscphlp_convertJSONToEvent( vscpEvent *pEvent,
                                const char *pstr )
```

> Added in 16.0.0.326

### Parameters

#### pEvent
The VSCP event that will be filled in.

#### pstr
A null-terminated string with one event in JSON format.

### Return Value
`VSCP_ERROR_SUCCESS` (`0`) indicates success. Possible error codes:
`VSCP_ERROR_INVALID_POINTER` (`pEvent` or `pstr` is `NULL`) and
`VSCP_ERROR_PARSING` (the string is not a valid event).

### Description
Read a VSCP event from a string in JSON format, the opposite of
[vscphlp_convertEventToJSON](vscphlp_converteventtojson.md).

The JSON object is the one [vscphlp_convertEventToJSON](vscphlp_converteventtojson.md) writes: `head`, `obid`, `datetime`, `timestamp_ns`, `class`, `type`, `guid`, `data` and `note`. Missing values are set to zero; only `class` and `type` are needed. The older keys (`vscpHead`, `vscpClass`, `vscpType`, `vscpGuid`, `vscpData`, `vscpObId`, ...) are read too.

The time is read in the current event format: when the head has frame
version 1 (`VSCP_HEADER16_FRAME_VERSION_UNIX_NS`, `0x0100`), the event gets
the nanosecond Unix time in `timestamp_ns`, and `year` and `month` are set to
`0xFFFF` and `0xFF` to mark it. Events with frame version 0 get the date
fields and the microsecond `timestamp`.
Without `timestamp_ns` the time comes from `datetime`, to the whole
second.

The library allocates the event's `pdata` for the data. Pass an event whose `pdata` is `NULL` (an existing buffer is not freed), and release the data with [vscphlp_deleteVSCPevent](vscphlp_deletevscpevent.md) when done.

#### C example

With the helper-library headers and standard C headers included:

```clike
vscpEvent event;
memset(&event, 0, sizeof(event));
int result = vscphlp_convertJSONToEvent(&event, "{\"head\": 352, \"datetime\": \"2026-12-28T13:14:15.123456000Z\", \"class\": 10, \"type\": 6, \"guid\": \"-\", \"data\": [137,2,0,230]}");
if (result != VSCP_ERROR_SUCCESS) {
    fprintf(stderr, "convertJSONToEvent failed (error %d)\n", result);
} else {
    printf("class=%u type=%u size=%u\n", event.vscp_class, event.vscp_type, event.sizeData);
    vscphlp_deleteVSCPevent(&event); /* frees the data */
}
```

#### JavaScript availability

See the [Node.js binding](bindings.md#nodejs) for C API access and native library availability.

### See Also
[vscphlp_convertEventToJSON](vscphlp_converteventtojson.md),
[vscphlp_convertJSONToEventEx](vscphlp_convertjsontoeventex.md),
[vscphlp_convertXMLToEvent](vscphlp_convertxmltoevent.md)



[filename](./bottom_copyright.md ':include')