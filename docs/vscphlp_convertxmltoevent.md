

```clike
int vscphlp_convertXMLToEvent( vscpEvent *pEvent,
                               const char *pstr )
```

> Added in 16.0.0.325

### Parameters

#### pEvent
The VSCP event that will be filled in.

#### pstr
A null-terminated string with one event in XML format.

### Return Value
`VSCP_ERROR_SUCCESS` (`0`) indicates success. Possible error codes:
`VSCP_ERROR_INVALID_POINTER` (`pEvent` or `pstr` is `NULL`) and
`VSCP_ERROR_PARSING` (the string is not a valid event).

### Description
Read a VSCP event from a string in XML format, the opposite of
[vscphlp_convertEventToXML](vscphlp_converteventtoxml.md).

The XML element is the one [vscphlp_convertEventToXML](vscphlp_converteventtoxml.md) writes: an `event` element with the attributes `head`, `obid`, `datetime`, `timestamp`, `class`, `type`, `guid` and `data`.

The time is read in the current event format: when the head has frame
version 1 (`VSCP_HEADER16_FRAME_VERSION_UNIX_NS`, `0x0100`), the event gets
the nanosecond Unix time in `timestamp_ns`, and `year` and `month` are set to
`0xFFFF` and `0xFF` to mark it. Events with frame version 0 get the date
fields and the microsecond `timestamp`.
Without the `timestamp` attribute the time comes from `datetime`, to the whole
second.

The library allocates the event's `pdata` for the data. Pass an event whose `pdata` is `NULL` (an existing buffer is not freed), and release the data with [vscphlp_deleteVSCPevent](vscphlp_deletevscpevent.md) when done.

#### C example

With the helper-library headers and standard C headers included:

```clike
vscpEvent event;
memset(&event, 0, sizeof(event));
int result = vscphlp_convertXMLToEvent(&event, "<event head=\"352\" datetime=\"2026-12-28T13:14:15.123456000Z\" class=\"10\" type=\"6\" guid=\"-\" data=\"0x89,0x02,0x00,0xE6\" />");
if (result != VSCP_ERROR_SUCCESS) {
    fprintf(stderr, "convertXMLToEvent failed (error %d)\n", result);
} else {
    printf("class=%u type=%u size=%u\n", event.vscp_class, event.vscp_type, event.sizeData);
    vscphlp_deleteVSCPevent(&event); /* frees the data */
}
```

#### JavaScript availability

See the [Node.js binding](bindings.md#nodejs) for C API access and native library availability.

### See Also
[vscphlp_convertEventToXML](vscphlp_converteventtoxml.md),
[vscphlp_convertXMLToEventEx](vscphlp_convertxmltoeventex.md),
[vscphlp_convertJSONToEvent](vscphlp_convertjsontoevent.md)



[filename](./bottom_copyright.md ':include')