```clike
int vscphlp_setKeepAlive( long handle,
                          unsigned long idle )
```


### Parameters

#### handle

Handle for the communication channel obtained from a call to [vscphlp_newSession](vscphlp_newsession.md).

#### idle
Seconds a connection may be idle before the operating system sends the first
keepalive probe. 0 turns keepalive off (the default). At most 4294967295.


### Return Value
`VSCP_ERROR_SUCCESS` (`0`) indicates success. Possible error codes:
`VSCP_ERROR_INVALID_HANDLE`, `VSCP_ERROR_PARAMETER` (`idle` does not fit in 32 bits).

### Description
Enable OS TCP keepalive for the session's connection. When it is on, the
operating system sends the first keepalive probe after `idle` seconds without
traffic, then one every `idle/3` seconds (at least 1), and reports the
connection broken after 3 unanswered probes. No VSCP protocol traffic is
involved, so it works in every mode (text, single-channel, binary, TLS).

This holds an idle line open: NAT routers and firewalls see traffic and keep
their state for it. It also lets a dead line be found while the session is
idle: the next command then fails and [vscphlp_isConnected](vscphlp_isconnected.md)
reports the session as not connected. Linux limits `idle` to 32767 seconds.

Set it before [vscphlp_open](vscphlp_open.md) or
[vscphlp_openInterface](vscphlp_openinterface.md); it applies to connections
opened after the call. If the operating system rejects the keepalive options
the connection is still opened and a warning is logged.

#### Reconnecting

The session API does not reconnect by itself. To keep a line open, enable
keepalive and open the session again when it has been lost, waiting a little
longer after each failed attempt:

```clike
vscphlp_setKeepAlive(handle, 30);
unsigned delay = 2;                         // seconds
while (VSCP_ERROR_SUCCESS != vscphlp_open(handle, host, user, password)) {
    sleep(delay);
    delay = (delay < 60) ? delay * 2 : 60;  // 2, 4, 8, ... 60 s
}

/* ... use the session; when a command fails: */
if (VSCP_ERROR_SUCCESS != vscphlp_isConnected(handle)) {
    vscphlp_close(handle);
    /* open again as above, then set filters etc. again */
}
```

The C++ `vscpClientTcp` class of the VSCP project, which uses the same
connection code, has this built in (`setReconnect()`), including a queue for
events sent while the line is down. See *Keeping the line open* in the VSCP
library reference.

#### C example

With a session handle named `handle`, probe an idle line after 30 seconds:

```clike
int result = vscphlp_setKeepAlive(handle, 30);
if (result != VSCP_ERROR_SUCCESS) {
    fprintf(stderr, "setKeepAlive failed (error %d)\n", result);
}
result = vscphlp_open(handle, "tcp://192.168.1.9:9598", "admin", "secret");
```


#### Python example

`pyvscphelper` has no wrapper for this function yet; call the C function
through the loaded library:

```python
from ctypes import c_long, c_ulong
import vscp
import vscphelper

result = vscphelper.lib.vscphlp_setKeepAlive(c_long(handle), c_ulong(30))
if result != vscp.VSCP_ERROR_SUCCESS:
    raise RuntimeError("setKeepAlive failed (error {})".format(result))
```

#### JavaScript availability

See the [Node.js binding](bindings.md#nodejs) for C API access and native library availability.

### See also
[vscphlp_setResponseTimeout](vscphlp_setresponsetimeout.md), [vscphlp_isConnected](vscphlp_isconnected.md), [vscphlp_open](vscphlp_open.md)



[filename](./bottom_copyright.md ':include')
