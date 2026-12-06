# Getting started with lanxt

lanxt lets stacks, and other programs, find each other on a local network without anyone
typing an address. It speaks mDNS and DNS-SD, which is what Apple calls Bonjour and Linux
calls Avahi or zeroconf: printers, speakers, smart TVs and many apps already use it.

## The idea

A **service** is something a program offers on a port: a chat peer, a game host, a web page.
It has

- a **name** people see, such as `Seth's Chat`;
- a **type**, such as `_mychat._tcp`: your own word (letters, digits and hyphens, 15 at
  most) with an underscore in front, then `._tcp` or `._udp` for the kind of socket;
- a **port**;
- optional **TXT entries**: small key and value pairs, such as `room` = `lobby`.

A program **announces** its services and **browses** for a type to find other programs'.
What it finds gives it a host, a port and IP addresses, and from there it is ordinary
sockets: lanxt finds the peer, your stack talks to it.

## One context, and a timer

```livecodescript
local sLan

on openStack
   put lanOpen() into sLan
   if sLan is 0 then
      answer "No network: " & lanLastError()
      exit openStack
   end if
   send "lanTick" to me in 250 milliseconds
end openStack

on lanTick
   if lanIsOpen(sLan) then
      if lanPoll(sLan) > 0 then readLanEvents
      send "lanTick" to me in 250 milliseconds
   end if
end lanTick

on closeStack
   lanClose sLan
end closeStack
```

**The timer is not optional.** lanxt has no thread of its own. `lanPoll` is where it reads
what arrived, answers other machines that are looking for your service, asks again for what
you are browsing, and notices that something has gone. Two to ten times a second is right. A
stack that stops polling stops being found.

The first time a program does this, Windows may ask whether to allow it through the
firewall, and macOS 15 and later asks whether it may find devices on the local network. If
the answer was no, a context opens and nothing is ever found.

## Being found

```livecodescript
local sService

command startHosting
   accept connections on port 4000 with message "peerConnected"
   put lanAnnounce(sLan, "Chat on " & lanHostName(sLan), "_mychat._tcp", 4000) into sService
   if sService is 0 then answer lanLastError()
   get lanSetTXT(sLan, sService, "room", "lobby")
end startHosting

command stopHosting
   get lanWithdraw(sLan, sService)
end stopHosting
```

Give each machine a different name for the same type. Adding `lanHostName()` does that.
lanxt does not check whether a name is already taken on the network.

`lanWithdraw`, or `lanClose`, tells the network at once that the service has gone. If the
stack is killed without either, other machines go on listing it until its time to live runs
out: 120 seconds unless `lanSetTTL` said otherwise.

## Finding others

```livecodescript
command startLooking
   get lanBrowse(sLan, "_mychat._tcp")
end startLooking

command readLanEvents
   local tEvent
   repeat
      put lanNextEvent(sLan) into tEvent
      if tEvent["kind"] is empty then exit repeat
      switch tEvent["kind"]
         case "found"
         case "updated"
         case "lost"
            put lanServices(sLan, "_mychat._tcp") into field "peers"
            break
      end switch
   end repeat
end readLanEvents
```

When someone picks a peer from the list:

```livecodescript
on mouseUp
   local tPeer
   put lanService(sLan, the selectedText of field "peers", "_mychat._tcp") into tPeer
   if tPeer["addresses"] is empty then
      answer "That peer has not said where it is yet."
      exit mouseUp
   end if
   open socket to (line 1 of tPeer["addresses"]) & ":" & tPeer["port"] with message "connected"
end mouseUp
```

`lanService` returns an array:

| Key | What |
|---|---|
| `name`, `type` | as in the event |
| `host` | the machine's name, such as `seths-laptop.local` |
| `port` | the port to connect to |
| `addresses` | IP addresses, one a line, IPv4 and IPv6 |
| `txt` | an array of the TXT entries, value by key |

Your own announced service is found by your own browse too. Leave it out of the list by its
name if you do not want to offer people a connection to themselves.

## What is out there

Any type works, not only your own:

| Type | What announces it |
|---|---|
| `_http._tcp` | web pages on devices: routers, printers, cameras |
| `_ipp._tcp`, `_printer._tcp` | printers |
| `_airplay._tcp`, `_raop._tcp` | AirPlay speakers and screens |
| `_googlecast._tcp` | Chromecast devices |
| `_ssh._tcp`, `_sftp-ssh._tcp` | machines that accept SSH |
| `_smb._tcp` | file shares |

`lanBrowseTypes` asks for every type there is; each arrives as a `type` event and
`lanTypes` lists them.

`lanResolve(sLan, "raspberrypi.local")` asks for one machine by name; a `host` event says
when `lanHostAddresses` has the answer.

## TXT entries

`lanSetTXT` sets a text value and `lanSetTXTData` any bytes. A key is 1 to 63 printable
ASCII characters with no `=`; a key and its value are 254 bytes together at most, and all of
a service's entries about 1000. Keys match whatever the case of their letters.

A finder reads text values from `lanService(...)["txt"]` and bytes with
`lanServiceTXTData`. Anyone on the network can read TXT entries and anyone can announce a
service with any name, so treat what you find as a hint about who is there, never as proof:
if it matters who the peer is, check it over the connection (sodiumxt has the tools).

## With no network

```livecodescript
put lanOpenLoopback() into tOne
put lanOpenLoopback() into tTwo
```

Loopback contexts never touch the network. They hear each other, inside one program, and
their services have the address 127.0.0.1. Everything else is the same code, so a stack can
be written and tested with two of them and then switched to `lanOpen`.

## When nothing is found

- **The timer is not running**, on your side or the other.
- **The network does not carry multicast.** Many guest, hotel and office Wi-Fi networks keep
  devices apart ("client isolation"), and mDNS never crosses a router: both machines must be
  on the same network segment. VPNs often get in the way too.
- **A firewall or a permission prompt said no** (above).
- **`lanCanAnnounce` is false**: another program holds the mDNS port and will not share it.
  Browsing still works.
- **The type is not the same on both sides**, to the letter.

`lanInterfaces(sLan)` lists the addresses the context is using; empty means the machine has
no network that can multicast.

## What lanxt does not do

- It does not check that a service name is unused before announcing it.
- It sends over IPv4 only (it reports the IPv6 addresses of what it finds).
- It does not run on Android or in a browser.
- It does not cross routers: that is what mDNS is.

[api-reference.md](api-reference.md) has every handler.
