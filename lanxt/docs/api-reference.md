# lanxt API reference

The 36 public handlers, from the doc blocks in `src/lanxt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has the conventions, the limits and
worked examples: loading a library, passing data, timers and events.

## The library

### `lanABIVersion`

`lanABIVersion() returns Integer`

Returns the ABI number of the native library that is loaded.

Returns: The ABI number; this binding needs 1.

### `lanLibraryVersion`

`lanLibraryVersion() returns String`

Returns the versions of the native library and of the mdns code inside it.

Returns: Text such as "lanxt ABI 1; mdns 1.4.3".

A good first call. It throws if the library on disk has a different ABI from this binding, which means the two come from different releases.

```
put lanLibraryVersion() into field "status"
```

### `lanLastError`

`lanLastError() returns String`

Returns why the last call was refused.

Returns: A sentence, or empty if the last call was not refused.

Every call that can be refused clears this first, so it always describes the most recent call.

### `lanOpen`

`lanOpen() returns Integer`

Opens a context on the local network.

Returns: A context handle, or 0 if the network could not be reached (<lanLastError> says why).

A context is one mDNS socket, joined to every network interface that is up, and everything it has heard. One is enough for a stack: it can browse for many types and announce many services. Up to 16 may be open at once.

```
put lanOpen() into sLan
if sLan is 0 then answer lanLastError()
```

### `lanOpenLoopback`

`lanOpenLoopback() returns Integer`

Opens a context that never touches the network.

Returns: A context handle, or 0 (<lanLastError> says why).

For trying a stack with no network and for tests. Loopback contexts hear each other and nothing else: what one announces, the others in the same program find, through the same code a network context runs. Their services have the address 127.0.0.1.

```
put lanOpenLoopback() into tOne
put lanOpenLoopback() into tTwo
get lanBrowse(tTwo, "_mychat._tcp")
put lanAnnounce(tOne, "Test Peer", "_mychat._tcp", 4000) into tService
```

### `lanClose`

`lanClose(in pContext as Integer) returns nothing`

Closes a context.

- pContext: A context from <lanOpen> or <lanOpenLoopback>.

Every service the context still announces is withdrawn first, so other machines stop listing it at once. Closing a context twice, or a handle that was never open, does nothing.

### `lanIsOpen`

`lanIsOpen(in pContext as Integer) returns Boolean`

Says whether a handle is an open context.

- pContext: A handle.

Returns: True if it is an open context.

### `lanOpenCount`

`lanOpenCount() returns Integer`

Returns how many contexts are open.

Returns: The number of open contexts, 0 to 16.

### `lanLoopbackPort`

`lanLoopbackPort(in pContext as Integer) returns Integer`

Returns the UDP port a loopback context listens on.

- pContext: A context from <lanOpenLoopback>.

Returns: The port on 127.0.0.1, or 0 for a network context.

A test can send DNS packets of its own making to this port.

### `lanCanAnnounce`

`lanCanAnnounce(in pContext as Integer) returns Boolean`

Says whether a context can announce services.

- pContext: A context.

Returns: True if <lanAnnounce> can work on it.

Announcing needs the mDNS port, 5353, which programs share. If another program holds it and will not share, a context still opens and can browse, and this is false.

### `lanInterfaces`

`lanInterfaces(in pContext as Integer) returns String`

Returns this computer's addresses on the networks a context uses.

- pContext: A context.

Returns: IPv4 addresses, one a line; empty if no network is up.

The list is read again every ten seconds inside <lanPoll>, so it follows a Wi-Fi network joined or left.

### `lanHostName`

`lanHostName(in pContext as Integer) returns String`

Returns the host name a context's services are announced under.

- pContext: A context.

Returns: A name such as "seths-laptop.local".

It starts as this computer's own name. <lanSetHostName> changes it.

### `lanSetHostName`

`lanSetHostName(in pContext as Integer, in pName as String) returns Boolean`

Changes the host name a context's services are announced under.

- pContext: A context.
- pName: One word, such as "kiosk-3" (".local" is added).

Returns: True if it was changed.

Refused while the context announces a service: withdraw it first. Two machines must not use one host name on a network.

### `lanSetTTL`

`lanSetTTL(in pContext as Integer, in pSeconds as Integer) returns Boolean`

Sets how long other machines may remember a context's services.

- pContext: A context.
- pSeconds: 1 to 4500. A new context has 120.

Returns: True if it was set.

If a stack stops without closing its context (a crash, a cable pulled), other machines go on listing its services for this long. A service withdrawn or a context closed is forgotten at once, whatever this is.

### `lanTTL`

`lanTTL(in pContext as Integer) returns Integer`

Returns how long other machines may remember a context's services.

- pContext: A context.

Returns: Seconds.

### `lanPoll`

`lanPoll(in pContext as Integer) returns Integer`

Does the library's work: hears, answers, asks again and forgets.

- pContext: A context.

Returns: How many events are waiting for <lanNextEvent>.

The library has no thread of its own. Everything it does happens here: packets that arrived are read, other machines' questions about this stack's services are answered, browses ask again, and a service not heard from in time is dropped. Call it from a timer, two to ten times a second, for as long as the context is open. It returns at once.

```
on lanTick
if lanPoll(sLan) > 0 then
repeat
put lanNextEvent(sLan) into tEvent
if tEvent["kind"] is empty then exit repeat
-- "found", "updated", "lost": refresh the list on screen
end repeat
end if
send "lanTick" to me in 250 milliseconds
end lanTick
```

### `lanBrowse`

`lanBrowse(in pContext as Integer, in pType as String) returns Boolean`

Starts looking for services of one type.

- pContext: A context.
- pType: A service type, such as "_http._tcp" or "_mychat._udp".

Returns: True if the browse is running (or already was).

Each service of the type becomes a "found" event when its host and port are known, an "updated" event if those or its TXT entries change, and a "lost" event when it is withdrawn or not heard from in time. The events come out of <lanNextEvent> after <lanPoll>.

```
get lanBrowse(sLan, "_ipp._tcp") -- printers
```

### `lanStopBrowse`

`lanStopBrowse(in pContext as Integer, in pType as String) returns Boolean`

Stops looking for services of one type.

- pContext: A context.
- pType: The type given to <lanBrowse>.

Returns: True if a browse was stopped.

The services found for it leave <lanServices> without "lost" events.

### `lanBrowseCount`

`lanBrowseCount(in pContext as Integer) returns Integer`

Returns how many types a context is browsing for.

- pContext: A context.

Returns: The number of browses started and not stopped.

### `lanBrowseTypes`

`lanBrowseTypes(in pContext as Integer) returns Boolean`

Starts looking for the service types on the network.

- pContext: A context.

Returns: True if it is running (or already was).

For a network explorer: every type any machine announces becomes a "type" event, and <lanTypes> lists them. Browse a type with <lanBrowse> to see its services.

### `lanStopBrowseTypes`

`lanStopBrowseTypes(in pContext as Integer) returns Boolean`

Stops looking for service types.

- pContext: A context.

Returns: True if it was running.

<lanTypes> is empty afterwards.

### `lanTypes`

`lanTypes(in pContext as Integer) returns String`

Returns the service types seen on the network.

- pContext: A context on which <lanBrowseTypes> is running.

Returns: Types such as "_http._tcp", one a line.

### `lanServiceCount`

`lanServiceCount(in pContext as Integer) returns Integer`

Returns how many services a context has found.

- pContext: A context.

Returns: The number of services found and not lost, of every browsed type.

### `lanServices`

`lanServices(in pContext as Integer, in pType as String) returns String`

Returns the names of the services found of one type.

- pContext: A context.
- pType: A type being browsed, such as "_http._tcp".

Returns: Service names, one a line; empty if there are none.

The list is what the events have described so far: a service is in it from its "found" event to its "lost" event. Give a name from it to <lanService> for the service's host, port and addresses.

```
put lanServices(sLan, "_mychat._tcp") into field "peers"
```

### `lanService`

`lanService(in pContext as Integer, in pName as String, in pType as String) returns Array`

Returns everything known about one found service.

- pContext: A context.
- pName: The service's name, from an event or <lanServices>.
- pType: Its type.

Returns: An array, empty if no such service is known. Its keys are "name", "type", "host" (such as "printer.local"), "port", "addresses" (IP addresses, one a line, IPv4 and IPv6) and "txt" (an array of the service's TXT entries, value by key).

A TXT value is given as text (UTF-8). For one that holds other bytes, use <lanServiceTXTData>.

```
put lanService(sLan, "Seth's Chat", "_mychat._tcp") into tPeer
open socket to (line 1 of tPeer["addresses"]) & ":" & tPeer["port"]
```

### `lanServiceTXTData`

`lanServiceTXTData(in pContext as Integer, in pName as String, in pType as String, in pKey as String) returns Data`

Returns one TXT entry of a found service as bytes.

- pContext: A context.
- pName: The service's name.
- pType: Its type.
- pKey: The entry's key.

Returns: The value's bytes; empty if there is no such service or key.

TXT keys match whatever the case of their letters.

### `lanResolve`

`lanResolve(in pContext as Integer, in pHost as String) returns Boolean`

Asks for the addresses of a computer by its .local name.

- pContext: A context.
- pHost: A name such as "printer.local" (".local" may be left off).

Returns: True if the question was accepted.

The answer arrives as a "host" event out of <lanNextEvent>, after which <lanHostAddresses> has the addresses. A name nobody answers to gets no event.

```
get lanResolve(sLan, "raspberrypi.local")
```

### `lanHostAddresses`

`lanHostAddresses(in pContext as Integer, in pHost as String) returns String`

Returns the addresses known for a computer's .local name.

- pContext: A context.
- pHost: A name such as "printer.local".

Returns: IP addresses, one a line; empty if none is known.

Addresses are known for hosts asked for with <lanResolve> and for the hosts of found services.

### `lanAnnounce`

`lanAnnounce(in pContext as Integer, in pName as String, in pType as String, in pPort as Integer) returns Integer`

Announces a service on the network.

- pContext: A context.
- pName: The name people see, such as "Seth's Chat": 1 to 63 bytes, with no full stop in it.
- pType: The service type, such as "_mychat._tcp".
- pPort: The port the stack listens on, 1 to 65535.

Returns: A number for the service, to give to <lanSetTXT> and <lanWithdraw>; 0 if it was refused (<lanLastError> says why).

Every machine browsing for the type finds the service within a second or so, and those that start browsing later find it by asking, for as long as the stack keeps calling <lanPoll>.

```
accept connections on port 4000 with message "peerConnected"
put lanAnnounce(sLan, "Seth's Chat", "_mychat._tcp", 4000) into sService
get lanSetTXT(sLan, sService, "room", "lobby")
```

### `lanSetTXT`

`lanSetTXT(in pContext as Integer, in pService as Integer, in pKey as String, in pValue as String) returns Boolean`

Sets one TXT entry of an announced service.

- pContext: A context.
- pService: The service's number, from <lanAnnounce>.
- pKey: The key: 1 to 63 printable ASCII characters, with no "=" in it.
- pValue: The value, as text.

Returns: True if it was set.

TXT entries are a service's small print: a version, a path, a room name, anything a finder should know before connecting. A key and its value are 254 bytes together at most, and a service's entries about 1000. Setting a key again replaces its value. Other machines hear the change as an "updated" event.

```
get lanSetTXT(sLan, sService, "version", "2.1")
```

### `lanSetTXTData`

`lanSetTXTData(in pContext as Integer, in pService as Integer, in pKey as String, in pValue as Data) returns Boolean`

Sets one TXT entry of an announced service to any bytes.

- pContext: A context.
- pService: The service's number, from <lanAnnounce>.
- pKey: The key.
- pValue: The value, as binary data.

Returns: True if it was set.

As <lanSetTXT>, for a value that is not text (a public key, say). A finder reads it with <lanServiceTXTData>.

### `lanWithdraw`

`lanWithdraw(in pContext as Integer, in pService as Integer) returns Boolean`

Stops announcing a service.

- pContext: A context.
- pService: The service's number, from <lanAnnounce>.

Returns: True if it was announced and is now withdrawn.

Other machines are told at once, and see a "lost" event.

### `lanAnnounceCount`

`lanAnnounceCount(in pContext as Integer) returns Integer`

Returns how many services a context announces.

- pContext: A context.

Returns: The number of services announced and not withdrawn.

### `lanEventCount`

`lanEventCount(in pContext as Integer) returns Integer`

Returns how many events are waiting.

- pContext: A context.

Returns: The number of events <lanNextEvent> has yet to give out.

### `lanNextEvent`

`lanNextEvent(in pContext as Integer) returns Array`

Returns the next event, oldest first.

- pContext: A context.

Returns: An array with the keys "kind", "name" and "type"; an empty array when no event is waiting.

"kind" is one of five words.

```
repeat
put lanNextEvent(sLan) into tEvent
if tEvent["kind"] is empty then exit repeat
if tEvent["kind"] is "found" then
put lanService(sLan, tEvent["name"], tEvent["type"]) into tPeer
end if
end repeat
```

### `lanEventsDropped`

`lanEventsDropped(in pContext as Integer) returns Number`

Returns how many events were thrown away because nobody read them.

- pContext: A context.

Returns: A count, 0 unless more than 10000 events were left waiting.
