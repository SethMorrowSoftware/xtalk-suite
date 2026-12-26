# Getting started with mqttxt

MQTT is how small devices and home-automation systems talk: everybody connects to one
program, the **broker**, and sends short messages to named **topics**
(`home/kitchen/temperature`). Whoever has subscribed to a topic gets what is published to
it. Home Assistant, ESP32 and Arduino boards, Tasmota and Shelly plugs, Zigbee2MQTT and
most sensors speak it. mqttxt lets a stack be one of the things that connect.

You need a broker to talk to. Home Assistant has one as an add-on (Mosquitto broker);
`mosquitto` runs on any PC or Raspberry Pi; many routers and NAS boxes can run one.

mqttxt is one script library. To install it in the IDE, download the `mqttxt` package, an
`.lce` file, from the [extensions site](https://sethmorrowsoftware.github.io/xtalk-suite/#mqttxt),
open **Tools > Extension Manager**, click **+** and choose it. Or put
`src/mqttxt.livecodescript` where your app can reach it and start using it:

```livecodescript
start using stack (specialFolderPath("resources") & "/mqttxt.livecodescript")
```

or paste the whole file into a stack's script. Nothing else is needed: it uses the
engine's own sockets, in OXT-Beyond, HyperXTalk and LiveCode Community 9. In a web page it
uses the browser's WebSocket (see "In a web page" below).

## 1. Connect, listen, say something

```livecodescript
local sClient

on openStack
   mqttConnect "mqtt://192.168.1.10"
   if the result is not empty then answer the result
   put it into sClient
   mqttSubscribe sClient, "home/+/temperature"
end openStack

on mqttMessage pClient, pTopic, pMessage
   put pTopic && pMessage & return after field "Log"
end mqttMessage

on mouseUp
   mqttPublish sClient, "home/kitchen/light/set", "ON"
end mouseUp

on closeStack
   mqttDisconnectAll
end closeStack
```

That is a whole app. Three things to know about it:

- **Nothing waits.** `mqttConnect` returns at once with a number for the client in `it`,
  and the connection is made while your app runs. You may subscribe and publish straight
  away: what you ask for is kept and sent when the connection is up.
- **What happens later arrives as messages**, sent to the object whose script called
  `mqttConnect`: `mqttConnected`, `mqttMessage`, `mqttDisconnected`, `mqttError`,
  `mqttSubscribed`, `mqttUnsubscribed`, `mqttPublished`. Write a handler for the ones you
  want. A handler must not be `private`. It runs with that object's own stack as the
  defaultStack, so `field "Log"` is the one beside it, whichever window is in front.
- **A command answers in `it` and reports a refusal in `the result`**, as text that begins
  "mqttxt:". Check the result where it matters. Nothing throws.

## 2. Topics and subscriptions

A topic is levels separated by slashes. When you subscribe you may use two wildcards: `+`
stands for exactly one level (`home/+/temperature` gets every room's temperature), `#` for
everything below (`home/#`), and `#` only at the end.

Give a subscription a handler of its own and each kind of message goes to its own place:

```livecodescript
mqttSubscribe sClient, "home/+/temperature", 1, "temperatureArrived"
mqttSubscribe sClient, "home/door/#", 1, "doorChanged"
```

and, in the same script:

```livecodescript
on temperatureArrived pClient, pTopic, pMessage, pInfo
   put pMessage into field "Temperature"
end temperatureArrived
```

`pMessage` is text when the bytes are UTF-8, otherwise the bytes. `pInfo` is an array:
`data` (the bytes, always), `qos`, `retained` (true when the broker had kept the message
from before you subscribed), `duplicate` and `filter` (the subscription that matched).

`mqttTopicMatches("home/+/temperature", "home/attic/temperature")` answers the same
question without a broker.

## 3. Publishing

```livecodescript
mqttPublish sClient, "sensors/attic/temperature", "21.5", 1, true
```

The fourth parameter is the **quality of service**: 0 sends the message once and does not
ask whether it arrived (right for a reading that is replaced a moment later), 1 makes sure
it arrives, possibly twice, 2 makes sure it arrives exactly once. Not every broker does 2:
RabbitMQ takes such a message as one at 1, and grants 1 to a subscription that asks for 2
(`mqttSubscribed` says what was granted). The fifth is **retain**:
the broker keeps the message and hands it to everybody who subscribes later, so a new
subscriber learns the last state at once. To clear a retained message, publish an empty
one to its topic with retain true.

`mqttPublishData` sends bytes exactly as they are (a picture, a file).

Each publish gets a number, in `it`; your object is sent `mqttPublished` with that number
when the message is on its way for good. While there is no connection, messages wait in a
queue (1000 by default, the `maxQueue` option) and go out when it is back.

## 4. The address and the options

The address says how to reach the broker:

| Address | Meaning |
|---|---|
| `mqtt://host` | plain TCP, port 1883 |
| `mqtts://host` | TLS, port 8883 |
| `ws://host/path` | WebSockets, port 80 (path `/mqtt` when you give none) |
| `wss://host/path` | WebSockets over TLS, port 443 |

A port, a user name and a password can be part of it:
`mqtts://user:password@broker.example:8883`. Write a character that is not a plain letter
or digit as `%XX` (`%20` for a space, `%40` for `@`, `%2F` for `/`). A host alone means
`mqtt://host`. Some services want a key in a WebSocket address, after a `?`: it is sent to
the broker, and like a password it is shown nowhere, not in the log and not in an error.

`mqttAddressInfo` reads an address the same way and connects nowhere: it is how to check
what someone typed, or to show where a client will go, before `mqttConnect`.

```livecodescript
put mqttAddressInfo(field "Address") into tWhere
if tWhere["error"] is not empty then
   answer tWhere["error"]
else
   put tWhere["host"] && "on port" && tWhere["port"] into field "Where"
end if
```

The second parameter of `mqttConnect` is an array of options; every one can be left out.

| Option | Default | Meaning |
|---|---|---|
| `clientId` | made up | the name the broker knows this client by; two clients with one name throw each other out |
| `username`, `password` | from the address | the broker's user |
| `keepAlive` | 60 | the longest silence, in seconds: the client pings the broker before it has been quiet that long; 0 turns pings off |
| `cleanSession` | true | false asks the broker to keep your subscriptions and what you missed while away (needs a `clientId` of your own) |
| `willTopic`, `willMessage` or `willData`, `willQos`, `willRetain` | none | the last will, below |
| `verify` | true | false accepts any certificate: for trying something out only |
| `caFile` | none | a file of certificates (PEM) to trust in place of the computer's own |
| `timeout` | 15000 | how long one try at connecting may take, in milliseconds |
| `pingTimeout` | the timeout | how long the broker may take to answer a ping |
| `reconnect` | true | false makes the client stop after a failure, until `mqttReconnect` |
| `reconnectMin`, `reconnectMax` | 1000, 60000 | the wait before the first new try, and the longest wait |
| `target` | the caller | the object that is sent the messages |
| `maxQueue` | 1000 | how many messages may wait to be sent |
| `maxInflight` | 20 | how many messages of quality of service 1 or 2 may be unacknowledged at once |
| `maxPacket` | 16777216 | the largest packet, in bytes, that the broker may send |

An option that is not in this list, or has a value it cannot take, is refused in
`the result` before anything is connected.

## 5. Staying connected

A connection that is lost comes back by itself. Your object is sent `mqttDisconnected`
with the reason (or `mqttError`, when a try at connecting failed), the client waits
`reconnectMin` milliseconds and tries again, then twice as long each time up to
`reconnectMax`. When it is back your subscriptions are made again, what was not delivered
is sent again, and you are sent `mqttConnected`.

Some failures cannot be waited out: a wrong password, a `clientId` the broker does not
take, a certificate that is not trusted on the first connection. The client then closes
(`mqttState` says "closed") and `mqttError` says why. Put it right and call `mqttReconnect`, or end the
client with `mqttDisconnect`.

**While your app is busy** (a long loop, a large file) nothing is read from the connection.
That is no silence of the broker's, so a time limit that runs out meanwhile is given once
more. The broker has a limit too: it hangs up on a client it has not heard from for one and
a half times `keepAlive`. An app that works for longer than that without a
`wait ... with messages` loses its connection, and gets it back afterwards.

**Cancel only timers of your own.** mqttxt looks after its connections with a timer. A
script that goes through `the pendingMessages` and cancels every one of them stops that
timer too. It starts again when something arrives or when you publish; in a web page
nothing arrives without it, so there it is only when you publish. Keep the ids of your own
messages (`the result` after `send ... in`), and cancel those.

**The last will** is a message the broker publishes for you if you vanish without saying
goodbye (the laptop went to sleep, the network dropped). It is how others learn that you
are gone:

```livecodescript
put "panels/front-door/status" into tOptions["willTopic"]
put "offline" into tOptions["willMessage"]
put true into tOptions["willRetain"]
mqttConnect "mqtt://192.168.1.10", tOptions
```

Publish `online` to the same topic, retained, in your `mqttConnected` handler, and the
topic always says how you are.

`mqttDisconnect` says goodbye (no will is published) after it has sent what was queued.
`mqttDisconnectAll` does it for every client at once, without sending what was queued:
call it in `closeStack`.

For a script that just wants to connect, do one thing and be done, there are two commands
that wait while the rest of your app keeps running: `mqttWaitForConnection` and
`mqttWaitForDelivery`.

## 6. TLS: who is trusted

With `mqtts://` and `wss://` the broker's certificate is checked against the computer's
trusted authorities and against the host name in the address. A public broker with a
certificate from a public authority should need nothing more; if it is refused, give
`caFile` that authority's own file. (No test of mqttxt's reaches a public broker, so this
is what the engine is documented to do, not what a run has shown: docs/testing.md.)

A broker at home usually has a certificate that you made yourself. Give the client the
authority that signed it:

```livecodescript
put specialFolderPath("resources") & "/my-home-ca.pem" into tOptions["caFile"]
mqttConnect "mqtts://homeassistant.local", tOptions
```

`caFile` is a file, not a folder, and it applies to this client only: the rest of your
app's connections trust what they trusted before.

The name in the address has to be a name the certificate is for. A certificate for
`homeassistant.local` does not cover `192.168.1.10`. If you reach the broker by its
address, make the certificate for the address, with the address as its common name as well
as in its list of alternative names.

`verify` false accepts anything, and with that gives up what TLS is for. Use it to find
out whether a certificate is the problem, never to leave it that way.

**One thing no library can do for you.** The check is the engine's. Engines up to
OXT-Beyond 0.2.9, and those of LiveCode Community 9 and OpenXTalk Lite, accept a trusted
certificate that has no common name for any host (docs/engine-findings.md, finding 12).
With a `caFile` of your own authority, which signs nothing but your broker, that leaves
nothing to exploit; for a public broker, use an engine that has the fix.

**On Windows, for a script that runs without a window** (an engine started with `-ui`),
use OXT-Beyond 0.2.8 or later with `mqtts://` and `wss://`: an older one, and LiveCode
Community 9's, keeps back what you publish on a quiet TLS connection until the broker
sends something (finding 6). Apps with a window are not affected.

## 7. WebSockets, and in a web page

Some brokers are reachable only over WebSockets, and a web page can reach a broker no
other way. `ws://` and `wss://` work everywhere mqttxt does. Many brokers want the path
`/mqtt`, which is what you get when the address has none; Mosquitto takes any.

**In a web page** (a stack played in OXT-Beyond's web Stack Player) the engine has no
sockets, and mqttxt uses the browser's WebSocket. The handlers and messages are the same.
What differs:

- the address must begin `ws://` or `wss://`, and the broker must have a WebSocket
  listener (in Mosquitto: `listener 9001` with `protocol websockets`);
- a page served over https may open only `wss://`;
- the browser checks the certificate, by its own rules, so `caFile` and `verify` are
  refused there: the broker needs a certificate the browser trusts;
- when a connection cannot be made the browser tells a page nothing about why. mqttxt's
  error lists what to check.

## 8. Home Assistant

Home Assistant's MQTT integration finds devices by itself: a device publishes a short
description of itself (in JSON) under the topic `homeassistant/`, and appears. So a stack
can be a sensor or a switch in Home Assistant with nothing set up by hand there.

`examples/home-assistant-device.livecodescript` does that. Paste it into a stack's script,
then:

```livecodescript
haStart "mqtt://user:password@homeassistant.local:1883"
haReport 21.5
```

and a device with a temperature and a switch appears in Home Assistant under Settings,
Devices and services, MQTT. Flip the switch there and the stack is sent
`haSwitchChanged true` or `false`. The script is short and commented: change the names in
its constants, add sensors of your own the same way.

The other direction needs no example: to watch or control what Home Assistant already has,
subscribe to its devices' topics and publish to their command topics. In Home Assistant,
the MQTT integration's page has "Listen to a topic": enter `#` there and you see every
topic that passes.

## 9. ESP32 and Arduino boards

A board and a stack never talk to each other directly: each connects to the broker. Agree
on topics, and they are in touch. A board that measures publishes to, say,
`workshop/bench/temperature`; the stack subscribes to it. The stack publishes `ON` to
`workshop/bench/lamp/set`; the board subscribes to that and switches its pin.

On the board, use the MQTT client that belongs to its world (PubSubClient or
arduino-mqtt in the Arduino IDE, the built-in client in ESP-IDF, `umqtt` in MicroPython,
or ready-made firmware such as Tasmota and ESPHome, which speak MQTT out of the box).
Small boards usually speak plain `mqtt://` on port 1883 inside the home network, with
quality of service 0 or 1.

`examples/mqtt-desk.livecodescript` lets you try all of this with no hardware at all: a
desk with a pretend thermometer and lamp that talk to the stack through whatever broker
you give it, a log of everything that passes, and a box to publish from.

## 10. When something goes wrong

Every refusal and every failure is one line that begins "mqttxt:". The ones you are most
likely to meet:

| It says | What to look at |
|---|---|
| could not connect to host:port (...) | the address and the port; is the broker running, and does a firewall let you through? |
| no answer from host while connecting | the same, or a host that does not exist |
| the address has an @ after its path has begun | a `/`, `?` or `#` in the password: write it as `%2F`, `%3F` or `%23` |
| the broker refused the connection: the user name or password is wrong | the user in the broker's own settings |
| the broker refused the connection: it does not take the clientId ... | some brokers allow only names they know |
| the certificate of host is not for that host name | the name in the address and the names in the certificate (section 6) |
| the certificate of host was refused (...) | the broker's authority is not trusted: `caFile` |
| host closed the connection while TLS was starting | a port that does not speak TLS, or a certificate that is not trusted |
| host closed the connection instead of accepting it | the port: one that wants TLS or a WebSocket, or that is not a broker's at all |
| host closed the connection instead of answering the WebSocket request | the port: not a WebSocket's |
| host answered the WebSocket request with "..." | not a WebSocket port, or the wrong path |
| the broker closed the connection | another client with your `clientId`; or the broker's own log says why |
| the broker stopped answering | the network between you and it |
| not connected, and no more than N messages wait for the connection | you publish faster than the connection comes back: `maxQueue` |

`mqttLastError(sClient)` gives a client's last one again. To see what really passes, turn
on the protocol log:

```livecodescript
mqttSetLog true
-- ... later
put mqttLog() into field "Log"
```

It notes every packet sent and received and every change of a connection, and never a
password or a user name.

**If your app uses libMQTTxt**, an older MQTT library, it goes on working when mqttxt is
installed: the engine asks a stack's own script and the libraries it uses before an
installed extension. But use one of the two in an app, not both. `mqttConnect`,
`mqttPublish`, `mqttSubscribe`, `mqttUnsubscribe`, `mqttDisconnect`, `mqttReconnect` and
`mqttIsConnected` are in both, with other parameters, and the library that is asked first
answers for the two.

## What it does not do

MQTT 5 (it speaks 3.1.1, which every broker understands); a client certificate of your own
(the engine's sockets offer none, so brokers that demand one, such as AWS IoT Core's
default, are out of reach); an IPv6 address written in brackets; a proxy; keeping the
queue when the app quits.

[docs/api-reference.md](api-reference.md) has every handler and message.
