

```clike
int vscphlp_convertXMLToEventEx( vscpEventEx *pEventEx,
                                 const char *pstr )
```

> Added in 16.0.0.325

### Parameters

#### pEventEx
The VSCP eventex that will be filled in.

#### pstr
A null-terminated string with one event in XML format.

### Return Value
`VSCP_ERROR_SUCCESS` (`0`) indicates success. Possible error codes:
`VSCP_ERROR_INVALID_POINTER` (`pEventEx` or `pstr` is `NULL`) and
`VSCP_ERROR_PARSING` (the string is not a valid event).

### Description
Read a VSCP eventex from a string in XML format, the opposite of
[vscphlp_convertEventExToXML](vscphlp_converteventextoxml.md).

The XML element is the one [vscphlp_convertEventExToXML](vscphlp_converteventextoxml.md) writes: an `event` element with the attributes `head`, `obid`, `datetime`, `timestamp`, `class`, `type`, `guid` and `data`.

The time is read in the current event format: when the head has frame
version 1 (`VSCP_HEADER16_FRAME_VERSION_UNIX_NS`, `0x0100`), the event gets
the nanosecond Unix time in `timestamp_ns`, and `year` and `month` are set to
`0xFFFF` and `0xFF` to mark it. Events with frame version 0 get the date
fields and the microsecond `timestamp`.
Without the `timestamp` attribute the time comes from `datetime`, to the whole
second.

#### C example

With the helper-library headers and standard C headers included:

```clike
vscpEventEx ex;
memset(&ex, 0, sizeof(ex));
int result = vscphlp_convertXMLToEventEx(&ex, "<event head=\"352\" datetime=\"2026-12-28T13:14:15.123456000Z\" class=\"10\" type=\"6\" guid=\"-\" data=\"0x89,0x02,0x00,0xE6\" />");
if (result != VSCP_ERROR_SUCCESS) {
    fprintf(stderr, "convertXMLToEventEx failed (error %d)\n", result);
} else {
    printf("class=%u type=%u size=%u\n", ex.vscp_class, ex.vscp_type, ex.sizeData);
}
```

#### JavaScript availability

See the [Node.js binding](bindings.md#nodejs) for C API access and native library availability.

### See Also
[vscphlp_convertEventExToXML](vscphlp_converteventextoxml.md),
[vscphlp_convertXMLToEvent](vscphlp_convertxmltoevent.md),
[vscphlp_convertJSONToEventEx](vscphlp_convertjsontoeventex.md)



[filename](./bottom_copyright.md ':include')