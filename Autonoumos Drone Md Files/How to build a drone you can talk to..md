# **How to build a drone you can talk to.**

A Holybro X500 on PX4, a telemetry radio, MAVSDK, a local speech model and a language model, in the order I actually built them. Everything here was flown, for real, in Istanbul.

[Start at step 1](https://www.techwithharoon.com/projects/ai-drone/#aircraft)[Watch it fly](https://www.youtube.com/@techwharoon)

Lift-off, Istanbul, 8 November 2026\.  
The architecture

## **Everything on the laptop, one radio, and a transmitter that outranks all of it**

![][image1]

Solid black is the order path. Dashed blue is the model, consulted only when the grammar cannot parse. Dashed green is the camera. Orange is the pilot.

* [01The aircraft](https://www.techwithharoon.com/projects/ai-drone/#aircraft)  
* [02Fly it by hand first](https://www.techwithharoon.com/projects/ai-drone/#sticks)  
* [03The simulator](https://www.techwithharoon.com/projects/ai-drone/#sim)  
* [04Talking to the flight controller](https://www.techwithharoon.com/projects/ai-drone/#mavsdk)  
* [05The telemetry radio](https://www.techwithharoon.com/projects/ai-drone/#radio)  
* [06The commands](https://www.techwithharoon.com/projects/ai-drone/#commands)  
* [07What the software watches](https://www.techwithharoon.com/projects/ai-drone/#telemetry)  
* [08Pilot override](https://www.techwithharoon.com/projects/ai-drone/#override)  
* [09Voice](https://www.techwithharoon.com/projects/ai-drone/#voice)  
* [10The camera](https://www.techwithharoon.com/projects/ai-drone/#camera)  
* [11The safety layer, briefly](https://www.techwithharoon.com/projects/ai-drone/#safety)  
* [12A field day](https://www.techwithharoon.com/projects/ai-drone/#field)

Step 01

## **The aircraft**

A Holybro X500 V2 with a Pixhawk 6C, about 1.3 kg with a 4S pack, flying stock PX4. Nothing on the airframe is modified; the camera sits on its head-mount bracket, zip-tied to the frame.

| Part | Why |
| :---- | :---- |
| Holybro X500 V2 kit | frame, motors, ESCs, props, power module |
| Pixhawk 6C | flight controller, PX4 v1.16.0 flashed from QGroundControl 5.1 |
| Holybro M10 GPS | GPS plus compass, on the mast |
| 4S LiPo | one pack is one flight; carry two |
| RadioLink AT9S Pro | transmitter and receiver; the thing that always wins |
| SiK telemetry radio pair, 915 MHz | laptop to aircraft MAVLink link, 57600 baud |
| DJI Osmo Action 4 | the camera, on its head-mount bracket, zip-tied to the frame |
| MacBook Pro, Apple Silicon | runs Whisper, the detector, the executor and the voice |

Flash PX4 from QGroundControl, pick the X500 V2 airframe, do the sensor calibrations, and set the barometer as the height reference. GPS altitude near buildings will drift metres in seconds and the estimator believes it; the barometer does not lie that way. Two estimator parameters make that stick. They are in the full guide, with the flight logs that justify them.

[Full airframe setup guide →](https://www.techwithharoon.com/guides/holybro-x500-setup-guide/)[Why the barometer, from the logs →](https://www.techwithharoon.com/journal/2026-10-19-the-barometer-was-honest-all-along/)

Step 02

## **Fly it by hand first**

Before a single line of software touches it, fly it in Position mode on the sticks until arming, hovering, and landing are boring. Everything the software does later is a subset of what you can already do by hand, and you are the fallback for every one of its mistakes.

The transmitter layout is deliberately minimal. One three-position switch and one guarded switch.

Channel 10**Flight mode**up: Position · middle: unassigned · down: Land

Channel 9**Kill**motors stop instantly, the aircraft falls; guarded, used once, for a person at risk

Sticks**Arm by gesture**no arm switch; any stick input in an automatic mode switches back to Position

Failsafes as configured: RC loss for half a second goes to Return. Telemetry loss does nothing, on purpose, because losing the laptop must never change what the aircraft does. Low battery is a warning and the pilot lands on it. Auto-disarm two seconds after landing.

Land on the switch is the abort, and it is what I use whenever something looks wrong. Kill drops the aircraft where it is. The one time I used it, the aircraft lost its battery tray and a landing leg.

Step 03

## **The simulator**

PX4 SITL with Gazebo Harmonic runs natively on an Apple Silicon Mac and the x500 model is in the box. Every feature on this page was flown in the simulator before the field, and every incident was reproduced there before the fix was trusted.

```
cd PX4-Autopilot
./Tools/setup/macos.sh --sim-tools
make px4_sitl gz_x500            # the aircraft
make px4_sitl gz_x500_mono_cam   # the same, with a camera for the vision work
```

Three things cost me a day. The first Gazebo launch takes minutes while macOS checks the plugins and PX4 gives up waiting; launch again and it attaches to the running world. The sim airframe takes RC only over MAVLink, so manual modes need a joystick in QGroundControl. And reattaching the Gazebo GUI can pause the world, which freezes PX4 with no message.

What the sim is for: the command sequence, the altitude logic, and the override latch. What it is not for: radio loss, GPS multipath, prop noise over the microphone, or compass alignment. The field found all of those.

Step 04

## **Talking to the flight controller**

MAVSDK-Python, the native binding. It speaks MAVLink to PX4 over whatever link you give it: UDP to the simulator, a serial port to the telemetry radio. The executor uses a handful of calls and nothing else.

```
from mavsdk import System

drone = System()
await drone.connect(system_address="serial:///dev/cu.usbserial-XXXX:57600")

await drone.action.set_takeoff_altitude(2.0)
await drone.action.arm()
await drone.action.takeoff()                       # judged by telemetry, not by the ACK

# one move is one reposition in Hold; nothing streams setpoints
await drone.action.goto_location(lat, lon, alt_amsl, yaw_deg)

await drone.action.land()
```

The design decision that shaped everything: no Offboard mode, no setpoint streaming. Each approved order is a single reposition. After it, the aircraft is holding position on its own, and if the laptop dies mid-flight nothing changes. Every PX4 failsafe stays in force the whole time.

Three things the real aircraft taught that the simulator did not: PX4 drops repositions sent too close together, take-off levels off short of the target, and PX4's altitude reference is not where you think it is. The spacing, the top-up rule and the height frame the executor uses are in the full guide.

[The LLM to PX4 guide →](https://www.techwithharoon.com/guides/how-i-connected-an-llm-to-px4/)

Step 05

## **The telemetry radio**

A pair of SiK radios on 915 MHz, 57600 baud at the serial port. The executor opens the port and forwards the MAVLink stream to QGroundControl on UDP 14550, so both can see the aircraft at once. Turn off QGroundControl's SiK autoconnect or it steals the port.

In Istanbul the aircraft-side noise floor reads 91 at the park against 20 to 25 at home, because GSM-900 sits next to the band. Downlink survives, uplink commands get lost. Three things fixed it: error correction on both radios, lower telemetry rates, and the executor judging every command by what the aircraft does instead of by whether an acknowledgement came back. An arm that is followed by armed telemetry got through; a take-off that never starts is disarmed. The radio settings and the timeouts are in the full guide.

[The first handshake over the radio →](https://www.techwithharoon.com/journal/2026-10-11-eyes-and-a-first-handshake/)

Step 06

## **The commands**

A fixed grammar catches the orders that matter and maps each one to a MAVSDK call. These never touch the language model and are on the radio about 150 ms after you stop speaking. The model is only asked when a sentence does not parse, when you ask a question, or when you ask about the camera.

| You say | It does | MAVSDK |
| :---- | :---- | :---- |
| **"Hawk, take off"** | arm, take off to 2 m (0.5 to 5 m if you say a number) | action.arm, action.takeoff |
| **"go forward three metres"** | one reposition 3 m ahead on the current heading, in Hold | action.goto\_location |
| **"move right five"** | same, to the right; left, back, up and down likewise, 5 m max | action.goto\_location |
| **"turn right ninety"** | a reposition carrying the new heading | action.goto\_location |
| **"turn around" / "do a 360"** | 180, or two 180 legs with one read-back | action.goto\_location ×2 |
| **"what do you see"** | the latest camera frame, described in two sentences | no flight command |
| **"status"** | armed, airborne, height, heading, mode, distance from home | telemetry only |
| **"stop" / "hold"** | Hold mode now; no wake word needed | action.hold |
| **"land"** | Land mode | action.land |
| **"come home"** | Return to launch | action.return\_to\_launch |

Every order is read back from the parsed arguments before anything moves, so you hear direction and distance exactly as the software understood them. "Moving 5 metres right." If what you hear is wrong, "stop" is one word away.

Turns have a catch. PX4 ignores heading setpoints until its in-flight compass alignment, which only happens once the aircraft has climbed 1.5 m above where it lifted off. That is why the default take-off is 2 m. A turn ordered lower than that is refused aloud rather than fixed with an unasked-for climb.

[Seventeen logs to find that →](https://www.techwithharoon.com/journal/2026-11-04-seventeen-logs-and-a-metre-and-a-half/)[The nose and the switch →](https://www.techwithharoon.com/journal/2026-10-26-the-nose-and-the-switch/)

Step 07

## **What the software watches**

Six MAVSDK telemetry subscriptions run the whole time: position, in-air, armed, flight mode, health, battery. The executor keeps the latest of each with a timestamp and refuses to act on anything more than a few seconds old. Stale telemetry over a lossy radio looks exactly like good telemetry, so age is checked before every command.

From those it derives what the orders need: height above the lift-off point, the heading it last commanded, distance from home, whether the preflight checks pass, and which checks fail when they do, so a refusal says "global position not OK" instead of "no".

"Status" reads the same numbers back. Armed, airborne, height, heading, mode, distance from home. Say it before every take-off; it is the cheapest preflight you will ever do.

Step 08

## **Pilot override**

The flight-mode subscription is also the override detector. The executor knows which modes it asked for. Any mode it did not ask for, Position, Land, Return, Altitude, Manual, means the pilot moved a switch, and the executor latches: every running routine aborts, no further command is sent, and the latch only clears when the aircraft disarms. A spoken "stop" is refused while the switch says Land, because sending Hold would take the aircraft back from you.

HawkYou have control, sir. Standing by.

This exists because of 13 October. A take-off came up short, the top-up loop was still running, I selected Land, and the loop's next attempt put the aircraft back into Hold and climbed it a metre from the ground. I hit kill. The flight log showed exactly which command did it. The latch went in that night, was reproduced in the simulator by selecting Land mid-take-off and mid-move, and has held on the real aircraft every session since.

LOG\_40 · 2026-10-13 · X500

* 0.1sTakeoff commandHawk  
* 6.4sTakeoff → Hold, levelled at \~1.8 mPX4  
* 13.2sMode switch → LANDRC  
* 21.3sSet mode → HOLDHawk  
* 21.6sReposition to the 2 m targetHawk  
* 22.7sKILLRC

From the flight controller’s ulog. Source 245 is Hawk, the AI pilot. RC is the transmitter.

[The incident, from the ulog →](https://www.techwithharoon.com/journal/2026-10-13-the-day-it-climbed/)

Step 09

## **Voice**

Whisper small runs locally on the Mac through MLX at about 0.1 s per phrase. The listener records until it hears silence, caps the clip, and throws away Whisper's silence hallucinations before they cost anything. "Hawk" anywhere in the sentence is the wake word, and the mis-hearings it produces in the field, hog, hook, hark, are accepted on purpose.

Hawk's own voice comes from ElevenLabs, but every read-back is synthesised once and cached, so the common lines play instantly and offline. The microphone is muted while Hawk speaks, which took longer to get right than it sounds: the first version recorded its own eight-second reply and tried to obey it.

Prop noise is the enemy. A level-based silence detector never finds silence next to a running quadcopter, so the clip cap is what keeps orders from arriving seconds late. A voice-activity model is in as an option.

[Hawk learns to talk →](https://www.techwithharoon.com/journal/2026-10-10-hawk-learns-to-talk/)[Where the latency really was →](https://www.techwithharoon.com/journal/2026-10-24-the-twelve-second-takeoff/)

Step 10

## **The camera**

The Action 4 livestreams over Wi-Fi to a phone hotspot, into MediaMTX on the Mac, which hands RTSP to a separate vision process. That process runs a small YOLO detector on every frame at about 20 ms, serves the latest frame on localhost, and records "Hawk's eye" with the boxes drawn. The camera also records to its own card in full quality, which is the footage you actually publish.

"What do you see" sends the current frame and the question to the model and speaks two sentences. A background describer keeps an answer ready after every move, so the plain question is answered at once. A frame older than three seconds is never described as live, and a dropped stream is announced.

HawkA strait glints between green hills under a big, restless sky. Istanbul does rather show off, doesn't it?

Vision never starts a manoeuvre. The one thing it may do, with a flag, is put the aircraft into Hold after two consecutive sightings of a person, with no model in the loop.

[Streaming the Action 4 into OpenCV →](https://www.techwithharoon.com/guides/streaming-action-4-video-into-opencv/)

Step 11

## **The safety layer, briefly**

Everything above passes through one Python validator before it reaches MAVSDK. The model never writes MAVLink; it can only ask for the tools in step 6\. The limits are plain numbers in code: 5 m per order, a 10 m ceiling, 20 m from home, a 1 m floor for sideways moves, 2 s between motion orders, 3 s maximum telemetry age. Motion is refused unless armed, airborne, with a valid position. Take-off runs only if your own words contained "take off", "launch" or "lift off". There is no kill, no termination and no parameter write from software.

That is the whole layer, and it fits on a page. The hard part was finding out, flight by flight, which rules were missing.

Step 12

## **A field day**

One command starts everything: the radio link, the stream server, the vision process, the session recorder and Hawk.

```
./field.sh --cam --rec
```

Before "take off": GPS green in QGroundControl, the mode switch in Position, the kill switch released, "status" answered. The rest of the preflight, including the two things that cost me flights before I learned them, is a checklist in the full guide.

After: Ctrl-C the session, pull the ulog over USB. Three logs per flight, the pilot transcript, the executor events and the flight controller's own, all on one clock. Read the log before changing anything. Every fix on this page came from a log.

I ran a whole session once with the laptop's screen dead, driving it over SSH from a phone. It is not recommended, but it is how I learned that macOS gives the microphone to whichever process started the terminal session.

# **Flying with a dead screen**

The laptop's display died. Hawk flew anyway, driven from a phone over SSH, after a macOS microphone rule that cost most of the day. Then the latency turned out to be somewhere I had not looked.

*Written from the day’s logs.*

The MacBook’s panel stopped working. The machine is fine; you just cannot see it. For a laptop that exists to run a voice pilot in a field, that is nearly the end of the project, so the question was whether Hawk could fly with the laptop as a box and the phone as its window.

## **The microphone rule**

The plan was ordinary: Tailscale, SSH from the phone, a tmux session so a dropped connection does not kill the pilot mid-flight. The first test transcribed my voice fine. The second, inside tmux, heard nothing. Not quiet, nothing: a noise floor of exactly zero.

macOS grants microphone access to the process that launched the tmux server, not to the shell inside it. A server started from a terminal window has the microphone. A server started by anything else, in my case an SSH login, records silence forever, with no error. The fix is to start the tmux server from a real terminal once at home and only attach to it from the phone. I proved it both ways with a two-second recording: zeros under one server, real audio under the other.

The field then took one command from the phone. Took off, three moves of two metres that arrived within a metre, and the switch landed it. First flight of the aircraft from a phone.

## **The latency was not the voice**

Everything about the session felt slow, so I measured it afterwards instead of guessing. Transcription on the laptop: a quarter of a second. From the end of my sentence to the command leaving on the radio: a tenth to half a second. The voice pipeline was already fast.

What was slow was speech. After every order Hawk read it back, then made a model call for a witty line, then synthesised that line, all over the phone’s cellular link, and while Hawk talks the microphone is deliberately closed. So I was giving the next order into a closed mic for five to ten seconds and calling it latency. The field mode now says one short cached sentence per order and nothing else. Forty-five read-back phrases are pre-synthesised into a cache that survives reboots. The quips come back for recordings only.

The wake word got its own fix. The speech model hears “Hawk” as hog, hook, hock and hark often enough that orders were being dropped. All of those are accepted now, and the word can land anywhere in the sentence.

## **Three things I keep**

The session recorder: microphone, every spoken line with its timestamp, and the camera view with detection boxes, all on one clock, so the edit needs no clapper. A one-command launcher so the field is one line. And the lesson that “slow” is a measurement, not a feeling.

# **Fielding an LLM-controlled PX4 drone**

Twelve things that bit me between the simulator and the field, each with the log line that proved it and the fix that held. Safety layer, estimator, radio, voice, camera, macOS.

autonomy25 min28 October 2026  
*Everything here happened to my aircraft between 11 and 26 October 2026 and is in the flight logs.*

Connecting a language model to a flight controller takes an afternoon. Flying it takes weeks, and almost none of the time goes where you expect. This is the list I wish I had read first. The setup is a Holybro X500 V2 with a Pixhawk 6C running PX4, a SiK 915 MHz telemetry pair, a Mac running Whisper, a grammar, a validator and Claude, and a voice called Hawk.

## **1\. The safety layer you wrote is not the safety layer you tested**

On the 13th the aircraft climbed a metre off the ground on the way down, hard, and I hit kill. The log said: my altitude top-up retried on a timer, the retry fired after the pilot had selected Land, and the call it used switched the aircraft back to Hold before repositioning. The validator checked every command’s arguments and never checked who was in control.

Fix: a latch. The executor watches the flight mode continuously. Any mode it did not command means the pilot has it: every routine aborts, nothing further is sent. Then reproduce the incident in the simulator before trusting it.

## **2\. A new voice order must not clear that latch**

My first version cleared the latch on any new order, reasoning that a new order is new intent. Thirteen days later the log showed: pilot selects Land, 0.4 s later a voice “move left” executes. In a field with people talking, orders arrive whether you meant them or not. The latch clears when the aircraft disarms. Nothing else.

## **3\. Lost acknowledgements are normal on a noisy radio**

A 915 MHz SiK link in a city sits under the cellular band. Commands arrive and their acknowledgements do not. MAVSDK reports a timeout and your code thinks the command failed while the aircraft is already doing it. Judge by telemetry: after an arm or takeoff command, watch the armed flag and the landed state for eight seconds. If nothing happened, disarm. Also turn on error correction in the radios and keep the phone two metres from the dongle.

## **4\. The estimator’s height reference is not the estimator’s height**

I moved the height reference to the barometer after the climb. The next session the aircraft sank onto the grass believing it was two metres up. GPS altitude was still fused, and at PX4’s default noise values a GPS altitude at half a metre of claimed error outweighs a barometer at three and a half. The reference parameter chooses the origin; the fusion bitmask chooses the data. Drop GPS altitude from the fusion and the barometer is finally in charge.

## **5\. Multipath is not a parameter problem**

Next to buildings, thirty satellites and a claimed thirty-centimetre accuracy still give you a position that wanders two metres in twenty seconds and a preflight check that refuses to arm. No parameter fixes reflected signals. Fly on open ground, or add a downward optical-flow sensor with a rangefinder, which is how consumer drones hover still.

## **6\. Your latency is probably in your own queue**

I measured every stage after a slow session. Transcription 0.1 s. Spoken order to command on the radio: 0.15 s median. The moves that felt slow waited twelve seconds behind the takeoff routine, because PX4 levels off thirty centimetres short and my top-up reposition never closed that gap and burned its full timeout. Make routines pre-emptable by the next order and only correct real shortfalls.

## **7\. The microphone is closed while the aircraft is talking**

If the pilot speaks while a model-generated quip is being synthesised and played, you are talking into a muted microphone for ten seconds. In the field, one short cached read-back per order, no model round trip. Pre-synthesise every phrase the grammar can produce. The conversational layer is for the video.

## **8\. Telemetry heading lags; never compute from it mid-manoeuvre**

PX4 faces the waypoint on a reposition unless you give it a yaw, so sideways moves swing the nose and the camera. Holding “the current heading” from telemetry made it worse: mid-turn, the current heading is stale, and the move re-commanded the old one. Hold the heading you last commanded.

## **9\. The wake word will be misheard, so accept the mishearings**

Whisper renders “Hawk” as hog, hook, hock, hark and hulk. Accept aliases and one-edit variants, let the word land anywhere in the sentence, and keep a short attention window after an order so follow-ups can skip it. Hold and stop never require it. And never let the pilot read a Python exception aloud.

## **10\. Phones are bad access points, and one phone is worse**

The camera streams to the laptop over a phone hotspot. A phone cannot host a hotspot and talk to the camera’s own Wi-Fi at the same time, so the camera app on the hotspot phone cannot start the stream. A USB cable from the phone to the laptop adds a second interface on the same subnet and stalls the TCP stream after seconds. Two phones, no cable, hotspot phone on a box, aircraft on a stand during setup because a Wi-Fi antenna at grass level is the worst link there is.

## **11\. macOS gives the microphone to whoever started the tmux server**

Run the pilot in tmux so a dropped SSH session does not kill it mid-flight. Start that tmux server from a terminal window, not from an SSH login, or the microphone returns exact zeros forever with no error. And on a Mac, opening a second input stream on the same device stalls the first; one stream, with taps.

## **12\. A forgotten session records the room**

The recorder and the transcriber do not know the flight ended. Twice I found hours of room audio and transcribed conversations in the logs. Idle the pilot after ten minutes on the ground, keep recordings out of version control, and read the transcript log before you push anything anywhere.

## **The part that does not change**

Kill is for a person about to be hit. Land on the switch is for everything else, and in every override in my logs it has been perfect. Three kills from height have cost a battery tray and a landing leg. The aircraft was fine every time I used the mode switch instead.

[image1]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAnAAAAEfCAYAAADBWfuxAABd3ElEQVR4Xu29e3RW1bn/+/u/f5wxNuOc3z57nGEduvfxeFpqW7cd6uZUW9ti+dUtTWupu6I0lktRiChyqVIQhJYgF4W0hss2iAgaFFFIkWCsAcFwEYkNEgwkGCD3+/0l4TnrmXNd5/uuN+9lrff6/Yzx5F1rzrku78y6fN451+V/9A9epWijuy9ALZ19dKmpi75q7EQgEAgEAoFAeBDsVg2t3cK1VP+yx/9QE8JFV98QdXT3EwAAAAAA8Bd2rub23iAfi0rg2AgBAAAAAEBi6ewZCPKyUQWubyBAbZ196rwAAAAAAECCYBdjJ4tY4AAAAAAAQGrA9yCMKnDoNgUAAAAASB2GAsPU2z/kLnB8wwIAAAAAAEgtLrd0uwvc5eZutTwAAAAAAEgBQgocP3sEAAAAAACkJiEFji+QAwAAAAAAqUlIgcPNCwAAAAAAqUtIgeNXOQAAAAAAgNQEAgcAAAAAkGZA4AAAAAAA0gwIHAAAAABAmgGBAwAAAABIMyBwAAAAAABpBgQOAAAAACDNgMABAAAAAKQZEDgAAAAAgDQjqQLXNxCg4eERNRkAAEAa0ts/RDX1rdTTN6hmAQA8JqkCBwAAIPMYGbkmRA4A4B8JE7grLXi/KgAAAACAFyRE4L5q7KDA1WE1GQAAAAAAxIDvAhe4imvcAAAgm+nuxTVxAHiN7wIHAAAgu7l2jaiprUdNBgDEAQQOAACA75y/hJsaAPASCBwAAADf6eodUJMAAHHgq8DhWUAAAAAAAN7jq8ANBfy88zRAHZ0BNTEkkZbzko72FHlsSqCfIrt+OPF1BAAAAIDY8FXgon90yAmaMSdPDOXMWWRLr6Kc3ELbOOdvobOHiiln5qsy4ZNCyt9zlMr3brHSRrTpZm6gC6cOUHmfPqGetlZbjpG2a55cJp16lRbuif86jZwpeXS29hxNnqLPV0/b08KfS20lgyk/dIBy8gq1z6NSqS7tpdnFjSKP52FglCk/476+HSWraMZ67bu/tpYmb6wSaUfXaeuhTbdn8wrqNQq2aMtc+CotnplHF/Sk+mK5nvy565JM4+UXnCKxTms/sdJ4Pcw6BwAAAIDv+Cpw1/jWo6g4QU+9fY6eX1dI9Z9YwnZ0TR6VLMmjDltJQypMdIE7WFxIMzZLWeE0QzSMTzPNlscCV37oEOVMd0piSJrOqSlB5MzbKz55vvVG2pRCmj1l0agCR9RoTi/QZCl3zQEpSSEErt4Q0xDYl2/AAifSOo/SWT3NkDS7rIUWuKW0NjcvSOCY2bZ1AwAAAIC/+Cpw0XNCtDZx96MhEEyuJgcdpRto02mrZCiBE2kjXZYkRSFwTM4Ue6tfaCo3Lhi1s9FN4Dr2rIpJ4EK2wNnLuGAsPzePxVHKqdECZ/+u0Qgct1IePAeBAwAAAJJJSgocYwlcP+Xk7dCk7hzlLCkzSxbpDWGmiBgCp2F2XZ5+lZ4v6xeDa4/JJDPtUKGZZgjc0XVzg8UwBnLyisXn9rl51GSkCYHq0kQncQLHrZayS5TrUK6T0QJX+de5ZjnuauX6rH9jKe25ItMCZRvEpz3NkM+cJauCBM6+bgAAAADwl9QXuHPFtLBE3hCQM8WSjtnT84Q0lFzUEzSB43Euc7DGaiNb/LgsZ0ekTV9ljpvXwLHoTLHSY6Vy81KxzBnrDplpRguYZy1w4rtqse6EmRZMP03KlXVSr78Qw+xCpVY6aHuu5uypeTQpT7nOcIozzVj3orw8h8BxnMUzOgEAAICE4avARX8TAwAAAAAAGA0IHAAAAABAmgGBAwAAAABIMyBwAAAAAABphq8CBwAAAAAAvAcCBwAAAACQZkDgAAAAAADSDAgcAAAAAECa4avA4SYGAAAAAADvgcABAAAAAKQZEDgAAAAAgDTDV4EDAAAAAADeA4EDAAAAAEgzIHAAAAAAAGlGSgtc4OoIXWnpFuvT2NqT8mGsa99AQP0qvjE4NEyXm/U6agtep3SPBi34u/X0D6lf3Tf42s102u6iDaNOu3sH1a/uKw2NzfTkH5bR2Nt/QmPvyKz47v83gf6yeZv6lX2nuaPP932/vqkr4fugVwyPjJjbu/q9MiLa5Hfr6BlQvzrIAnwVuHhuYujuG6Te/sSJkJcMBYZFHQ4Pj6hZntLe3U8DQ1fV5IyE65LrdNDn78vL6E2ggCeTa9eILjV3afuZvyfmT0//g8Zcf0vWxK13/UytAs9pausV+38iMfbBdIF/2HYl+EdKMmFRzabvC1JU4Lxafirgx3cZ0c68/MsrW/FLOOqbvP9fpQsd3f78gl+4ZGWQ4GRLDAX8+SHgxzElGjp7BnzbB70i2XWUTFo6+tQkkKGknMB5texU4aoPrXCZVkfR4oe8ZnudtnX10cjINTU5Lk5VVgVJTbaF1zR39KpJScGPfdAruFU5m+FLI/zuqQCpga8CNxzlCWEwMCyWn2m0dnr3i4ibyKOt10ykobVbTYqZAW2b48h2vNrvDVSZycb44/I1arXERSq1rni5D3oFX/OGbkTv92WQmvgqcNHCF8tmIl7Wp5fzSmf4Al6vQJ1K2ru8u6aqqbklSGayNbzCr27uWPFyH/SKVG4ZTCQ9fYPiUhuQ2aSUwDVl6M7Hd6V6tTPx9SdAdk171WrW1J4a3VKpgFetF/c/+LsgkcnWCFz1ZjtN1nHZDS/3Qa+4nOXdp3a87PkBqUlKCVybhy0AqQQ/DoXvTPWCVL94OJH09HlTF162PKU7Xu2D3/6Pe4NEJluj5kKdWj0xkazjcji82ge9Ai1wFqiLzMdXgYv2JgavTh4G5csm0M3jJtC9hV9YiX0HRdrmem344AJxgPWblBG4yk3iuxvUFU0V42aby6frtfGJYtBezoDr6o7CS2py0vDq5BGPwBXMmSxP1DeNo21VqXdNULR4tQ/GI3CDfYOO8Wn7Lmlpobtkuew87bNcNLxcCJmvpiU6IHCJI15pse/PBjzObJ6inU+m7DTT7x7H55fJ5ni0iPOTNr+6wknmMrwk3roAqU9GC1zpHOMgOslM2zVTphXwMfXQ6pCi4jUpI3AkT2bH9LFp+glmeaUc3/agNj69RAyHOqBwXU3aBoEzqOYD7+1Tqa65haqP7BR15k0HZPLwah+MR+CYbXdZ403aeOeR1UHljLKLtM/S+kFN1r4Ima+mOfODpc/rgMAljnikZd63tP/XPUvEcNORrTTmxifFsHGOKJig5U/YKobvvlEbvlH+2I0VcX7S5le37TFfzkPx1AVIDzJf4LQd5F+ut2SED6j8i0cIXN1WMc6UL5toHnAf2dNilveC1BE4/SD04NtiWHz3D5fQmG+tMMd1lxPDN/NBSq8TFpM7rrda4OwnKM7jz222OjS2IHu93rv6tEjjdSidc49Z97Hi1ckjJoEbPhRm/S+JPP6OXF/Vm/Vf9VynCw6JElwH9vSCmm5zeNFxORf+4ZF3u1XP995kDbPU2Kc31kX8f+e8HWbdwuPVPhiPwG2u4jnIOjS+B38uOmTtl4PV1ndkgdtWw0MsY7YWZR05H+cJcpI+rQHPo+C4bb9vPi2m4+24er+1v8QSELjEEY+0TOT/1433UGWDcwvi4x5jCBzL2+pqdSsj83wy7TbZQFDwy++Z20DeQdk633lkhZm2eracn6MnqKHE2na0dYmHeOoCpAdZIXDlz44TJzzinefGBcEC13dQfFbrq8vDIXbPmEklgaPjfACR3QNjxq0n40QpxvV0OeyU3mkHbQIn6k2eECv3HaTyOtmyd0fBBTlBzVZ5YNLrVW5NUlCqSR4I7zbKxoFXJ4+YBM4m/4x50J3Dgibr1PiOeQuWUKVt22K4Dqbtlwd1cWLQ0zf/kocXmGXt26QxD/5Bwv8H+3wNITHmFev269U+GI/Ajbmet0v9hHr9am17krJWXa23lj10UOTzMGMXuF3ClYxuU7mN8vC0Hae16aV0cxGjRc9sgXvIank2Wux52L7txhoQuMQRr7Tcza1w+v9tsy5pDoHT80KiHxOk3LWI/dPAvk3dXSiPC9/leSkCZ5/3JP4BfZfcF2Ih3roAqY+vAhctXp08DAyB49aSSXsGRRM5i4gqcHWb/bkGwSClBI7kQaJOO8BM2y/HWQi45c3oPjXK2IcdAqdxh9EadPtjZplScwp5wDLq1R7il+kEeRKNF69OHjEJXJ/8pezkkEPgjO84WCdF1gjGXgfmdmoM2wTOwDiJGMP8f3CbrzGvWPBqH4xP4KQ4NWkntuXHB6lAT7t7sbV9MpzG2AWOfyAYwmfkG8P2lhVV4OYdkjJtlOX53Kuvh1v3baQBgUscXknLYLPsjmfUFrjV92nbYr7sTXCg/Kir22ffbljgnMcFc783Bc7Zqi+vjYu9a9WrugCpS3YInAZfz8A7Bx/CVYFTdzz+5eRlDaSawHHLxqRnV5gHEr72jcdFnejY64OH7QI32NVCTV3yZDhNk+Kb8+XBbt4RY4ovZLds1XrHfAwyQuBI1otzOwklcPLie3vXNOOFwNnny9czMpkicNMOcndmi9k9b6+TMXdZrWWMXeDEzQzD1rVwRrnSZm2gT3aLhmyBW1ZhlrVPB4ELj1f7oFfEIy38vzpmO0zzOP/nVIEz8oIkzn4eaXZexmBvgdvcINPENXdhWuDE8m6U230sxFMXID3IHoHjg6l+7VeQwDHt8uAudtpY+59ciFbgeB0KNr2qJgu8EDiqVMRqWLbk2HEefIJb4AqmT5D1dddUs8x7DVaLkIlZr9+jY+0yKRkCx+uweEXop+LHKnDMtPvGmd/5hp8bB1vnL+1tj8rr/cbcZf2I8ELg7PPl+RnzTZTA8bJnPPEHNVkQr8BxSKy7T/lGBaZ0xWrxyT9EGOc1cLdQuV6O+mzXa94lp+E0IXn1cls1dnWex5hHrXorLXxM5Cda4Lj8z38zTU0WGMdl2ZVnu/uxQd5A42wBv4Ue2Se/HQ/bGXM977OyW/iGcXI/LhD1J1uAzLhpoigvWoKMbYovj7hHXjPLRLMPegWv22NPPasmC+KVlmk/t/Zn4zwQSuCYibfJcp3GoV1pCJikX79683SbzA3q13Z+axK9F9QCJzGWP3GZvFQgVuKtC5D6+Cpw0b4HNJqTRzoRi8AZoeKJwPkAr6v9BJIIojl52OuU3xJgJx6ByzSi2QftdVr5D9ujesgbgcuUiFbgjDhQJm94MbALHF/2IK7rJf3u8ett+9/wIdolLoaXP6647C7zma5fSLFjadBvXqK6nXTzOP7R4OzCe49vNLpthSVwete0nWj2Qa+w19E/vhCd5iaQFgvURebjq8Al+yaGVCEegeP45u0/NvMgcBbRnDzUOv3fb/iOJnKtIg8CZxHNPqjWKYchchA4K2IVOCMMkbMLHLfU8nW99mmM/W/XdClZnMZLrl49wex9qMw3rqkyWja/R9X65RCqwJktySxw4+T1rMZNNQbR7INeodYPhyFykBYL1EXmA4FLACxw6gEnlmCRS1WBSwZq/cQSLHIQOAu1fmIJ7laFwFnxnXE/DUqLNrhb1S5w4g5vfk4Zf35LPprCEDgeZviZl3x9qiFrjP2RSkz1Ef2xFfdx12AYgfuJ7OaTXa0W6nomM7hbFdJigbrIfCBwCSCeFrj/eeN3qblFthQxEDiLaH79qwf7z6vOmnkQOIto9kG1Tg/+/bCZB4GzIp4WuO1vvmPmOQSOjOeW3ULlw1YLOLew/cuz8oYMhtMZlrk7HpxKY34p3yQgWuVukw+qpXrjsUCWwBl3YU472O24Bm75fU6Ji2Yf9Aq1jj48dNTMg7RYoC4yH18FLlqiOXmkE7EK3JI/rVWzIHA2ojl5GHU688ngi58hcBbR7INGndrFzQACZ0UsAmcXNwNV4Jp2TBVlGf5kgeMWNhY6A77TUTBcIcpY18IRHSuUN9WMuWkCNYlprJsY/uX2yVSp33TkuImB5LKMB9lGsw96hbGOdnEzgLRYoC4yHwhcAohW4EKJmwEEziKak0cocTOAwFlEsw/+4qHpapIJBM6KaARu3E9+oSaZJOu4HI5o9kGv+NUjM9UkE0iLBeoi84HAhaSRFpc0qokxE63AhcNLgStZvkhNGpXcvB1qElHnacqZMpeOGrfFMRf30knbqB94dfKIW+B6qrTvn0e83URONGU1ToSodx/wah+MSeD+WEZztM89GxYG55nxFyr6o5oWOg4fLwtKiyr09QlKjzKiEbhwJOu4HA6v9kGviE1aAvTUzLn0VIGtRU87fjG5eYtE2M8H6nFz1zNyPHd5mZm2OM/9RzhjP44u1od7z+wVx5FdZ+Q+uFhf9lPrDphloyG2ugDphK8Cd+3aNTUpLNGePGbnbTGH67Vo+vsOscHvOc0PejpNJVdk3snNvINp4xdrtXy5Y+XnbTAmpZOD6rSWwO1Zt4I2/V3feTurRJmO6J6OkrICt2seS4fGSBc9pX2v8isBOa5/T32M8rUDVO7cVWI4Z0qhnqozcoLWfqIPn36VDnIXTV8r0SeFZO/gmK3Nb+Hm4C6PePDq5BGXwGliNXlqnnmg55PB7IITIqvjfd7GArRw7iKavUQ/YDcdldvZmXPmLJjKPYVWGW2e9TVl4jERZ7X03Lyl1HRI1nvgipxebpO2bZrnq/+P4iHafdCNmARu2WGaf70hcH+hlb+dRfuPn6OvX/9z8blryzqRzgJ3WBuvOHlOTFf0QRUd/viUVs45Pxa4/9xQQf/6yKui/MqZPzfzjDRjGjGP41V6fq5Y3n/+Sa6PkV+0MpxYugcELnHEIi1rxY8vppaeeruR6psC4vjF5KyT+7IdPm4WnNJHRqpoT4sskzNPSh8ze8pS8WkcF4xzkYH9ODpbH86ZUywTBvkcZKVTexntUaaPhFjqAqQXvgqc3zcxdJSsIvFWuZYDYiMv0s+JvWV84jxBu+RzPOnoOt5BT9CMrbUygTn1qnyKvbYDBk/bSLOLG6ly41zq5cRz7xBf8p6zUt7O/3xudC1XqS5wk3OlzF7YqskpWd/zqYXvUMcx41ocKbFBAldTbNYz17Epc4rACVrOifl7hVcnj7gEjozti9FFX/v1vqumlp4v66eFU6xtJWfVUbNuqcf2jC8WX/1Ym7OkTNSd2B5t2yX/b4i6rG24hg/21ja9doqUt6Pn5ME/VqLdB92IR+A+2LJYG99EH2xfJdIrDuwQn4/tqhPpry/j8ov1z0205ldy+vmPz3LMr+Lzw/SLLVW0dLwc3/U5T8/Ds8x5H973Kq38oM4SufmaQH4uxXDq9nNifcz8me/Tou+HWO9RAgKXOGKRll5tf8vfe47WzlthCZsQuEaavE4exVjsDPi4OVs/ZpavkucWJid3rilsObrAMYFjVkODQSiBo0ArzZ6eRwdr5T44e4qcX87j4Vvz3IilLkB6kdYCx/BJsWD6IrHDcSucYIR3umCBM+VCh6ctXzU3xLRS4MwWKkEjzVi2hQoKZERDqgucedC6+I4mXY3OetJkZMaSQio/JoUjSOBCtcAxisAdfK1QO8DJNwx4hVcnD88Fjrie9LqdvsLcZgpeP035zmezCuqLrYO9OJgbdWffLi+ySJ+gp1bZt0H7Nh2gGXzwN2U6NmLZB0PhhcBJQTPGbxEyFixwt9D4J3bQB6fraOVvnfMzBO4X+vjrpsBtogJb2dc/N1re5LIqPn5Xjv/uXbE+PN3ruw+LmD9RWecIAgKXOGKRlkCn8aOn3hI1vQXOwH7c4+MmNx6IH7vi2OneAkfUqklgcCterm1+criV6vVjZ/0bS8W8TbHTfrjZBTJSYqkLkF6kvcBV/nUuPf93nq6fJq+SZ8dNc/jkWUWzX6sV3YOTckMLHP96msFlgqaVAkfniqnodJd2gl4guhNn5Monl082mrojJNUFrkj7ztwtvHimHDe/5/rTVLJEpnWclt/ZOJAVFFjXezwlxCxAk8V0XVTwfq0icLWi/gKnd3h6XZxXJw+vBW7tTCmq3LJ5cGUecY8Md0tzi5ysI2273Wq9johGaumprVUUqDkgylh112pul88/rgvhTPnLX05vbdPyfxagnPUhXrIdBbHsg6HwX+D0VrSZ71OB6Br9OVXs1sTsOasVzl3gtLyT8q7M/RsX07gXKmjpI9o8vjGLpn5Dtrj94tZbaNfxOrE+Rv5j26tonLrOEQQELnHEIi0BbvHWjvMlK/UeF8ZogVsmrz+z994Yx80Zy9bq7yJ2FzhL5PiYad1ZzJJ28KJ2YBgJ0Npjcp/jY0NAOw5vXyjnbwjchdINtl6OyImlLkB64avARUssJ4+FetdRKpOqAhcPa/eYbUNJw6uTR7wCl0nEsg+GIiaB8yDm692lqRQQuMSRytKy9pXgljg/SeW6AN6QUgLX2ml7SFEGwfIWbWukG6l2wEwmXslsW4Zud7HQ3u2NwH3vB/8ZJDLZGl9diuEK9BAk67gcDq/2Qa+AtFigLjKflBK4y83xXYCdqnT1Gu8ajJ9MldxoGRi6SleHo7wd2IXLLd1qUlbCN433DRj3HsfHEwueCxKZbA2vSNZx2Q0v90GvSLU6SiadPQNqEsgwUkrgkrVcv6n38Htlah1FS1O7ebVK3KBOJR0eHvAv1l8OEplsDa9Ita5+L/dBr2hoxY8xplf7ITYyEt1jvED64avAxdJt2JyCB4V4GdR+qXrFyLVr1NHt3Yk2HeEu6W4PWzWZ5g60bLZ1eisI9+Y8HCQz2Ra1dV+p1RIXXh2b48WPfdAr0KKO7tNsIeUEjpt9uWk+U2jxocuzqb1HiFy24tX2aYel2KsbTdIRP+qUUYUmm+KBh3+vVkfc8DaaCj/g/NpevKCnfyjlrs1LJPVNqfu/Ad6ScgLHNLX1etpqlSz44nhuyvYD3kmHU+z6k0TQ5WE3n0q2/mr16ro3N1SxyZbwi65e//aBSPDq/OAn2XqtMAv+MLpOs4aUFDiGW+J4XdIRvrCX69DvFp3Wzn7fl5Eq8GvZLjV1+S4b/H8bSNPtLhautHRTd5+/XWHvH/woSG4yOa77xh1qFXgO/9+8vDkqEox9MF3gfTmbWuL4msRUaJ0FicNXgfMKfnQG/6JK9eBnaPktGKHg7lQ+CavrkwnBdZqsO90Sud09/8rloDQ/YyiOH1csKYki93lvryHLRFhSWjp6g/7HXgX/mE7WPugV3K2qfi+/YsnK9UFpfkYm9FaB2EgLgQMg01n9erOalJK88tqbEDgAwpD/4stqEgC+AIEDIAVIF4EzugnXF76iZvkCBA6kGxA4kCh8Fbh4roEDAKQWt919n+Nar5ER/7vVIHAg3YDAgUQBgQMARIR6sf7/+7171CKeA4ED6QYEDiQKCBwAKUCqd6GqrW9G+A0EDqQbEDiQKCBwAKQAqS5wdsb+5qya5BsQOJBuQOBAovBV4AAAkXGsKjsfPDoaEDiQbkDgQKKAwAEAUhYIHEg3IHAgUUDgAABRUbCrRU3yDQgcSDcgcCBRQOAASAFwDVxoIHAg3YDAgUThq8DhJgYAIgMCFxoIHEg3IHAgUUDg0pTyN2opVEfWW3VqijuLC2vVpCC+OHk5onKjMjxE3QPWg1+jWU9fqLsSxzr00eI3vBWu42dwE0MoIHAg3YDAgUQBgUtTiuafpUtqosb842qKO6O2pDRepvuLvdkW6HI9PbC7yxyNZj194XhtHOvQRWPn16uJwAcgcCDdgMCBROGrwA2PXFOTgIomNmNnXqBLX16msTMuUunqs/RWXR/tWF1NpQNEcx4+S+Xa+KNTz4oWtzs16ar4so3unxpa4O5dXktfHLlIY5dfoS/eOEeLy9qodMM5ekFzNZ734pJWeuFZbRltlsA9oC1jUJkPw/lGiHHbejIz32igl5ZX00t1Wt6si/TCLG0+VRdpeZV9LpLSkgt070uXqfRIoxgf+2QtnT8u15N54PUWMX7vGx32yQS8/Le+7BTryXVwrzb+RWOf+BT5Wvr5zk5zPX+w+jK11DXT2Cfkyf+lz7uo/JUasZ5EvfTCkTZa/mx1SIEb+xut3o80aJ/n5HjQvOup9I0LpsA5591MLxzvpBf+oK2vN7tQSoKbGABwBwIHEoWvAgciQBM4u0jM10SBJYfjC02yfqCPv7BYEzliwagV5UZrgeNyRZpIvFTWKOSJW7943nZYShavraFH3+91pJuEbTUz0ptFGRYaXif1+5i4zMv4Pi/o37n0s+Btz5CnS7vP6XXAktVI82fJOlBbw85/3kBzNEEb+4fLxOtp1GdF/RDx+gpcWuDGbpD5Rl2p8+blWy1wLvOOAVwDFxoIHEg3IHAgUUDgko0iPEYLXMXWc7RDtJKdo0G6SnOeqBbywC1w5zu7hNiFErixf/iKLn1eT2OXXhGtd+cHRqj8tRohT28tPytaiLh1T85bnogf1cp1K/MRuEiXwZySNjEv0QI3msANN2vrdtFsgVMFjlvgWuqu0J2bg1t3WNjsrZBjHz4vrql7QG+FVCVLzKuxTStXK8a5lex86Xla/jlfg9dLRdo4t5KFWk9e1iWe1miBU+Z9/181sS5xtsBZ845dwiBwoYHAgXQDAgcSBQQuFRlwXtDe0nc17LhKdze3BunDncrF8YFQnaUxMmwtJ36uUndATZMIYVCWZb8hIpirzjrSvrP9WwfViYK9/oJQ/jfqvGPl5Nnw65StQOBAugGBA4nCV4HDTQzACzy5CxakJRA4kG5A4ECigMABkAIMDIZrUUwt0IUKgDsQOJAoIHAKx870IRAJj6fXXw5KS9VggVPT/AoIHEg3IHAgUUDgFPgRCXzSQCASGT+efT4oLVWDBU5N8zMASCcgcCBR+Cpw6Ugin3EFgMGpc/1qEgAgDYHAgUQBgVOAwAEAAIgVCBxIFBA4BQgcSAZ9YR+Lklok8iYGANINCBxIFL4K3NXh9DkpGUDgQDLAg3wByAwgcCBR+Cpw6XoTAwCJBgIHQGYAgQOJAgKnAIELpmJrNd07M7qT9vyXah3jY6do85hV7Uizs6/eaq0Vr+QaBa8kgt+vake+6xQAAGIDAgcSBQROIVsFrvtsvZCiz/Q3OvG7QO3j/I5TA35fa+mANvD5RZp/PLibvHzD2SDBKuL3yrvAZY33kvJL5HmcI9S7Xqm5gcY+WmPOv+WTWhr78Flq0Te10sIakS8ZoXunnKV/f+KCGGNZe2F3Ld251Ho0hSVwXeZyjfezOmmmsS9pdTTFEr45T5ylO+dfFMM8n417a6x583pq85rzvtyX1PoFAGQmEDiQKHwVuHQkWwWOX+IuPh+u1cdZVLqsl7nbBI6og8YuvkxzHnZvBXvAJnD8Avv5JY3mi+xDYX+xfLgWOBY8xhC4sb85r/0dorF/YEPU1vclbRnDjfTA3m6xzjPLrMdzCMmql/MPKYcUrgWOBU6b94Wv5LoO9Il3t7Ks8jQ8730D1rz5s9s2taxPq35VevuDRThVUeUcAGABgQOJAgKnkL0CpwuG3voUXuCIHuKWqifcH7JqFzgmXAscE7vA1cpPsZ7a+i7+SohiRb18If35zxvo3/XWPJYsXo+YBW5Ds6gHXtfBk7V0/18v0wuLLYFzTjtC+3Zf1IRNtgayIPN6lR5pc5QywDVwAGQGEDiQKCBwCtkqcN2fXxQn5gpbF6pD4ETaWdt4C7nVVKhuUHeBazbLmvPWux9DUn+Fxk6xulDPv39BDJ/Xu1Dfyj+nSVO13vrVTz94+KzZ7RmJwDm/o51mun/rZTFvQV+LKLtjqxQ3VeCMLtN7C6WYGfVb2hy6pS2dBA4A4A4EDiQKXwXu2rVralLKk60CFy0Vm91vSMhM9BY4AAAIAwQOJApfBS6dbmIYc/0tQfHyf29XiwHgKeo2x/Hf295QiwEA0gQIHEgUEDid5/68LuhECoDfPLtsVdptd67d2wAACBxIGBA4G//8r7emzUkUZA7pJG8MBA4AdyBwIFH4KnDpRktrmziJ3nLnvWoWAL5xuaFRbHf/ftfP1CwAQJoBgQOJAgKn8H/ccKuaBIDvpEvrGwAgPBA4kCggcArcCgdAouFWOABA+gOBA4kipQWuf/AaNbSPUGOH9tk2knnRLqO9J/SzwYA/dPaO0Pd//6X5/Ll7Hq9B6PGDmfIZexxF+0L/mInlGrgB/bjS0NpDHd0DKR/tXf1ifdu6rDd5eEX/YEDMu6WjL2i5qRjN7b2+1UUmkq0C1/nFISr/7f8m4shj11HFE/+a1fHJ7H816+PiO39Sq8sTfBW4eG5i6OyV8pZN0dWXfs/NSzc6e4aFgHx4skfNAgo/n18bUtZCpYWDjycDQ1fV5LThSms39fTLN3vES7rXBQs4CE82CtzRWTcIURlpP48IEZ89931RP8OD3r4MOyUFrrmT5W04SHCyIUZGIHF+cbklELV8ZDuHT/fGVWfcepMJeCFw9U1dalJa4tX5IVPJNoFjMfnylRlB0oJwRufp90RdeUnKCVxnX/bKmxHAH1hErrQG1GQwCifP9tPrBzrU5FHp6h0U3YWZQjzHxe6++AUwlYinLjKdbBK4Y3O/SV9unhokK4jQ0VP9AdW+tVStxpjxVeCifZXWwBDkzQjgLSxvze3p23WVbLj+2rvkD7JIXjcXuDpCvR60WqUal5ujb0XjH7JetOClGvVN3pwnMo1sErgzL00KkhRE+OBWuN6LlWpVxoSvAhctqsRkbbRB4Lwmnm5AQPTmBx306PKvxHAkdXmlpVtNyghi6RLO1OvGYqmLbMBN4Pb8MY94z8mZsoBypr+qZqcdrSf3BskJYvRoPVxEx+Z/R63OmIDApWj0D6q1A2JlT3knzVhZryaDKDHELRKBS9YxxG8Gh65GfWlIptbFUGCYAsP4saniJnBrp+Rpf7sod2stzZ7iXTdasjj95wlBcoKILLy6Fi6lBO4Kuk/N4LtwgTcsL2qije+0qskgSiIRN4NMbXVi+gaiu66P72LNVHqjrItswE3g6otXUI4mcZWa807eWKVmpx2Hp/3PIDFBRBZpIXDR/lJVJcYejz70Ij26s8EcP7WziH78UFFQuUhi/bR8OmUbr3qriMZOyA8qF33UezQfCJyXPLelkV7ZG/qZZn4w2NhMP3hUPkutvNG67m7mrGpbqei5N87p4yUxAtdCN49b4UjZNXMC3fzQTqKDC+iOwkuOPIOCCfwu2QVqsi9Ee21fpnYnMz0ZdnOGF7gJXEHeKqrPoJ6VQ4/+U5CYRBpFk75OLypRtP2joHJ+xY4ffY3yf/vHoPRERdYJ3ERNjCZuqTfHT20p1GSpMKhcJKEKXMOBHdq81gSViz4aNKl8MUR69AGB845ECtz53fJBuC+UtVFLZ58YfmC33J8eiEKAQhGNQPmBsfxIbmKIXeCCXyvG4wV12sCh1TRpW2iB2zxFk7xxq9VkX/BK4Ph7cfBXk5w200bnkFnOvfwlkeeQ3uMrRFqpNniHvix7cNnvap83LDhkTjLmxqnW9AoQuGDcBI4pLy4UrXBHa9P/ocjxCFz7hQoRBZpIFbz0thy/ElzOr9jN0vjkcjF8cvHX6KQtr1BbJ7W81wGBUwRu3sodWrxLF3n81BFaf7hfpB9+s5jmvXxaDK9YWUyFR/sdAvecllbFLWcLj4jx/3652JqPOe9im/C107x1FWL4YlWVlldEf6uSyzLKGsOH9x2gvCU7HPNav66Yfr+kmA7XBn9He0DgvCORAseSs8O+qAtfmeJjF7jzx+tpTmEtnR+Q1xCVv1FLhha1nKynxYVXxPBgYyvNX6r9Yj3e5RC4wbY2mpNfSxW2Fj6/ieYauHgF7pF9VlOFKSjNh2j1h7KWBusOUd70yVRaI8tV7lhCeQveluUGW2jRgiU0bYEldKu18W1VpKU/SXmr9XIx4qXAzXvwFrp3m/xOlfmahOavDyNkdiyBc0cK3JjrJ5spy8dJUWOBM1DHafiCSDumHb4L7ruFwp0NIHDBhBO4jjNHaVJuHm0q3kuTxDVx6Us8AmcEy1LhRtnyVrJ8Mn306Xk6UjCZTl84T0Nf7qPi5Q9oMYeGRPkKbXiyKHtg9WQ6cvwzcz5cboeW19xkjGvlWj6j4md/QLs3FjmHtfzT2jKKC4qobudk2vLg12jLcjnO67BGWyeenteFy+7Whncsn0ntLda8ef0OrH6A6kJ8p0giKwVubM6LooWL466cfFPgfqzlFR9roPXPrtFb0vpp7KMl1nR6tyZ/Hm63WuDyJml5k3aYy1jxUD7d9ewRqnjrNUdX6CRt+PY1VWK46vUtVFgzQntW8LLyaf1bFeLzrhVSEo3p5vG873uRivfJ/Cotbc+yNfS/VpbRqWNHRNqKE8Hf0wgInHckWuDcMASudPVZGvvwOfriyEVRnk/fRfPPktFOcmn3OS291pS/Rwvr6aV8TpPTG618LXXN4nPOR4n5NZ8ogTu2eJwmEE/qY5qEzDwoB+u2ytakvhIhGHXNLeJzuSZmpXP0LlStDKfdu2wnbV42lcbcOElMyq1NN9x2D723b6eUmjlWC1O0eClwdc1va5+yhYtbvo6ZYtYt1/Nb94jPav1QKoVMi9tkOsPfjcm7jfO+RzfcdAvlfchiawjcLdQkJzfHwwqcRnXhJL2srD83IHDBuAkc38Sw65PMuZnKa4Hj4TX3/xPl53ydPjpznvK18YqKj+jA/H/WhnlZH4k0Fqwj720Uwyc1qap56et05NMKav90lUjrb5fT5v90LFUU/9Eafm+5GN6yvYIO/FZ2oY4mcDtytOFtO6imeKaYtqZFznvN/Vr88uvaeT34O0USaSFw0aJKjD3CtcBdPCMlyQhOE59XNFH6ZbEQtou7i7Th3SKPxzl/3oEh53IqPzLn8cz+ZltenXO++uf6Kj2/6oCSf1p8Orpp9TxnWPKoBgTOOxItcFbbEdNLpUcaRZrZAjfcRw/o18hxlFNogZvP+Rua9VSnQDnjnFnGTyIRN4N4BI5hedimffXld9lamQyB07jjJl1kbn9MjBsCdzen2eSMy+walJJjTCuul5uw1SwTLZ4KHOkC1qCJ5bf42j8pcHk3Snm7eRx3DU/QRHQJVRdMFN9RIrtbGUPgaLibFk2fLOtFfD8pcHUsY9NLqGnbZPqXZyuChE0dZ6oLtGl4Ha6/R8lxAoELxk3gaKSLCgq26FGm5qYdfgicMcyx+/GvS/nSwxC4ej2fhw/8QxtuKTXLFCzfaOYZ8+Hr3ezD+YuLTIHjNPcu1CLH8kUslmk79gd/l2gCAmcKXLspTw0tJ81hbpX7/UIt3u2nhhPv0qOP5lPeATktC1xFtWwF23PJWkZVbbscvlIj8uxdn9wKl/fyu1r6FjHO+ZNel5In1yVY8P5bnzd33W4/ZeVFEhA470ikwP1Ak5w7X2o0x0tfqjYFyxC4O0WrmTzxGQL31tKzdF6f5qUnWMpqaePT2ufUi3qqJVD3ap8PlST+GVyJFLhtD2ry8EvZWmaiC9xgVws1dUlNnvatW+jm/C9MgRNyJkRIYpekVBW46tUTaLP2faeJhkYpcNx1ybJlp24zt4rp3aEsfA6BGxTjnUZLnU3giL4QnxNZ1IaDhU0dpy6re/buG9GFGi1uArc2V3aZrv2EaEbBaSU3/fBX4Coof9IcOdwiW9vcBI6vn5Plzoi0I1e8Ejg5P/v6GsuFwIVAlRh7uAucFCPuVh076UVTkg4XyGHuujTKGEJmdKHWiJsXLKla/3vu9lxDv58mu0cd61BeLNKEEPJ4pWx1G3u/3pVaaS2HPz9YVyCGb3/Q6NYdoYuHd4v5//ghOU1FS/D3NAIC5x2JFDhuBVFbyFr0k6ohcDMfdua/xbtblexO5Zj/kt6FOiC7SO0huHxFDPNdqfxZ7u37kV0xlu/3TQyCvoNCIuzXb5ktcLpg3D19ificd9zWhWp0Pepxg94al8oCZwiWVFJdnvTr0L770AL6riappeIFEFLSxtw0jsbcOMGULLvA3ayV5y7UMT/ZRJbAEd2s1wfDn+EEjscLavQRXo9vGa1+wUDggnETuE3T84gfurJwT2tGPAfOX4GTosR3p3KXajiBq994K6156AdU/PStIq1ZzzPmM5rAjZQ/KlvX9PGPHteGx/+TkLSq1TdR/s++Ti/mGK2AEDhXVImJJqouKd2hMceQdi61bkoYLcxWO5cIym/qDk4LERA470iowBkEBsVdqG50h8gLlca4zcct3S8MgTNFUuO5P68zxcBO3AIXAZ3N7iI52G610nlNKIG77e77aPGKtWqywE3gIoG/R6fyNcJ976YweX4AgQvGTeCYo5oYV25eQbvOJOa6VT/xQuDCxpXPqL3+THB6iBiq57tarZsaog1uxevWb4Awxo1hMe+6yNYj0kgLgfPyJoZsCwicdyRF4DIQQ9y+8St5HZU9VBIhcMnCEDiWNnsd+CFwqQ4ELhg3ges4c5q2F2yh3JlzadLjO9TstMN3gcvggMBleEDgvAMCFzlGV629m9RI++Z/naUZT/whSN7sAnfdY+NFnKq5YKZlGixwY278dlAd/PMP/4PONVjXLBp18cnZatvUmQUELhg3gdv0+FyavaSQDh5K/+vfGAhc7AGBy/CAwHkHBM4b7F2nqryoZEML3IoXNqAFDgIXhJvAGTTVnKacKYVqctoBgYs90kLgrl2LTkJUicnmgMB5BwTOG+wCx3xedTarBc7AEDkIHGDcBG7TMxtoz6Gj1NGTGe+PhcDFHmkhcNGiSkw2BwTOOyBw3qAKXDiySeBGAwKXXbgJXKYBgYs9IHAh4rkQ7yEtnBec5hb8aBL14bvxRRU996GaFioa6NGdDY40CJx3RCdwjbS4xHqOW/C4k00n1JTRyc1LzgXMm/IWqUlR4aXAFSy01qV+z1o6y3dajrTS7JlzafIzVvfSYqWuCp5ZIN4luXDzUUe6oOecyCs41KonBMT488XePug4KoG7UkZTZj2r/c8XUaV2WG0qWSuGjSi5QlSy3Pl/2fWMHLeXs5O7fJSHwJ7YoU+3gpoCzvmIeWn1PHlqHuVMXUBNI0QnN1t5+cXRXZ8FgQsm2wXuxUl36p/Ol9Vz2oGnb5KP/zgi7xg9u/E/xXjB09aL5atWG9PcSs3666tGjQ9mxvxWhNEitvl+REXbrUeiqAGBCxF56rPb2uUz39Q0t/Be4E6aDw8OH/WOZ9xxQOC8I1qBm13sFDjnuBN+KGeqM9uj6228FDiifspZuFcMzX6DXy9kjTOT9edkOdb9kpVPI/U0eZ3TnnNyN4jPkiV54nP2FF18tOm2G88184CoBE5bdoneAleUJ9eLObrOGt41L48qzTGiGa8Vi8+cedb3fept920wiE+sOnveVgeG8q61PYNsxpRVjnWhlgPW8CjwdBC4YLJZ4Prf+U9q/nSOeMWVkWY8263/rXvN9Ko/yVdjvVail7uy3izPD9Y1hrf86NagZSQ67A/5jTw+cjzTTo20ELh4b2IYe1+RHD4sX4HF7zj98ct14gX1PJ4nHpDbTj8uqBHj/PYFdR4scDU8fOkIPXNYvtw+5LRLKqTAXaqiGv0Bu8abFsT0ttiuv2FhzeOF1FAr34HK0/JDg2/X11nkaQJnzH/snI+0sh+Z8xj7bAV9sEY+4JfXDQLnH6EErnLjXDLeZbCwpMsa7zkkhE0dN5ixtVYOnCumknZrvP6NpdShfeaslA+OvfD+FvG5dspc8ckP72REGV1KDuqOky/KiCe1CmYEveS6y1yOkWec3OXJ2JbPEqOdrCtHtHU6IU/ZhgTxuxjtZZ/P5eU2muucM/1V7e8J2tMiX7qt4q3ASbiFjAn8fQM53hKpSQivgV3gts9x1guLTzCGCAYoxyZ4pgxp8y3SG+Rm68vmB6wy4n/Uck78j8IRrcD9Rm+Bs1oGgwVuti6f5as4Xa53zvQV+muXtLoZMYuL78LTGNuv/L/Z0L4jL49fmm4+b8wmcMymJYu06RaJFjheF+MVT5PENiFZqMtfb9kGIZiG+BnrDoELTTYL3Jo/7RCfr40fa6aZIsOvvJo+k9ovlFLB76SYDX25g9aM/xoVLl9llmeB43eR8oN5C4tKSTzA92kpeGvG32uWa7cve/8DQrTqN46lI/W8rI20u9zKFy+d/3I5VVxhKbxJpHVrQsmtazt+JNfVEEf7g3853j0uP0setqd/JN6pysuV46VivCpfr5P69fJ7/0O2LNZ/IF/xZUR2CNy0A6YczVtZLOPNOqo5UEwrXq+g3wthO0lr9LcgrHlUChy/QJ6D37xgb4FjSeJpJy4sNqc132eqL2fiJKv8xZoampyrS5ZbtNRT3roDtH1NgWi9G7vspC3faoET3+XADut7vHw6aN3s84XAeUcogbOf/PlEbx9nYVPHDXYZLyzVdINb34wWuPripUJAjLK9n2yh2Su30POGoGhisHCOPDkaAmcIixQrSza2z1XF5ARt159OYeQ5Be4EPbXKeMfiOyK9/pO9NGme7H50CtwJ8zscXcPjVgujsV4dZw5RzuNrZSEbfgicKWjtZY5WMikyToFjqbYzI8TT7HNyrddoWS1YXZRriLcuhozxNHzjf83/o5zcBXquO9EKXElLM+VMtdaLUQWuo2SVlHshnbrA2Vrg7BgCZ46rLazadzy4agEdtR/GbQJXfsYSyfzpc50tcDbM5Y8cFdsMBC4y3ATu5PoFottadlcn5zIKLwklcDtYvDj+YLWcmQLX9BkNGWVLNPH5cp948bwYb2FRk8P2FjgZVmsWv0XBLGcvYxM4+aaGIsfbEvLnr6fi+6W4mW9g0CSP3+QwmsAZy+G3N/Dni48/QBWluqCZAifX0SjDYazzbn5DxMMzHfPMKoFraKkRrWIXzxyhFSdG6JlfsvgM0V16i9vYSa9RQ1MDjb0vdAvcisPt9EFBIX3QYkw7okxbRxO31ZtdqHcJCdPSNtWJMnva24U4GvOcWHBWzmNSMVXt3CKGV/xevp5rxSP6/CdxS58icO3ddEr7ydtQe5Z+v7vbbFnkdYPA+UcogeMWtKLT3OoVkC1hp18V45VbV0ihUcd1cmbKlhI+QfIJ103gjFadyUKaaumpN2rF+ElyEziiolOtFGiqMlulTrbrBUhfbqDRzBNdjJ1cVp5URf5IF01aeUi0ZvHJu2SZLGu0pBjLMcrmzOGuOkXgaoo1kQpQ5ebg6+V8FTiNtTPzqLIlQPV/30JPFcvaUbt/1/5dpu9argmKtoiC92vNvO3POAWPT5hM0UKrtcpd4OT/KHB6h/gfhSN6gZNdqM+XubfAMTOWrdW7UqMXOMfL0fUu1MqNi6goRAvcLq0+Log7IQPaD1SlC9XGwZV54hq6TXrLp/EqKG7ZY1iomyBwQbgJnPEu1EwhSOBs3aAchpxZXYkf0Zr5sqWtULSCfUb5v5PvO+0/Pt+cLpzAvfvg16i95TwNfbpcG99HJaX6GxNGETjusn3tHfk2hSNPy/nvfkj/vF/7bNHWZXwkAieX114+J6TA8Wu5ePzsS3eKce5S5vGPnnTOMy0E7uqwrd0/AuwCExRXnK+fqmERso1f1Ls9I4ka5VVW6rzsUVXbLT6fWVPlTLe9bkt99ZY67oimbvOdrBzquhgBgfOOkAKn47ylX729Xx2Xwhbosbo7w9Hb7izX0R7Z63PydbHgLlo7gRFLwkLRa1/dkeB1t9PLNw24EnpaPwQumNDLtmOvx4KNVbacYNT/wWiMvvQoBY4Scxfq0b8q3aijEhhlG9AJOLdZtT7bGywpBZJQAsc/vJyhtJqmIUECF2Gor6Xqr7NeWxVRXLFa8oq5G1PNDxEV850Cpb52qz/SmyW47Cjr2217DReH/bVcRqSFwEWLKjHZHF19EDivyH+tOaIXsCcbFsOOzkgUIjlEI3CJkJZkwM+27BuI7n+UuXURvcxmA6EEjjl7yLoKMdIfc6nMxzP/ryAxQUQWGSlwjSFEJltjAMdFz/jwZA89uKhOTQZREo3AJesY4jcsb8Mj0f24ytS64HPFcJS9LNmAm8DZW88zoQWuav1/BYkJIrLISIFr6gwWmayMtuiuHQSjE418gGDW7WymP/z1iprsSlO7edVZRhFLa1pzR2bWRUNr9HWRDYQSOL7j2d6Falzjmc701H5Kw63nguQEET4uvbeCKlf+TK3OmPBV4KK9iSFw9VqwzGRhcEsk8JZbHjpLh09n5ok0EUQrwNxG1dEzoCanPc0ximlHd+bVRWNbrNc5ZjahBI4Jd/1qunLSdrcpIrLg1reRIW+60FNK4Ji+QUgc8AeWkHcPRXdROyB6eXcrfX4+egEZDAxnlLhcbo592xkMXFWT0prLzWh9c8NN4JjyvcXicT+Zwhcv59KJhd8JkhRE6Li8L59aT5Wo1RgzKSdwDF/Ar0pNtgTwl2hbkrKdFUVNcdVZV0S3OqY+LR19alLUeHVcTTaZ8j38wk3g+EHU/FgWJujhy2nM8fnfpmNPfzNIVhDOqN3xtGfXvhmkpMAxfKOXKjeZG8PiczAQ3cXRIDZYSJ5ef1lNBjYOVHSLeprw5Hk1K2qa2nqprcubLoNEMzAkj4fRPhLJDe52TNe6GNTrAoTHTeDsz4HLhJsY7Jx7ZZaQk95z7q+PytZoO/KqqJsjj1+vVlvc+Cpw8cI6096Tua1xV7Ro7MAdp8lg5bZmISiI0PGzuReoud3bbr/Wzj5xbKlv6tKCP1M5ukSXKQucH/hVF9OeeDYoLd7g9eSbN1jgwOi4CRw/PHu2eAuDfIVZJsKikgrxkR5qejKi4smbqb9Bf3+fx6S0wAEAAIiML8/X0pjrb6F//fb31SyQQFwFrucc5U6Xd6GexCnWVwx5ynQgcAAAkAGwvBkBkoebwDmfA+d8Ny7wFgicB0T7wEsAAADRc67mgkPgBgYy4+aRdCSUwHW0d1F96RaqvNIlhvNLrfcrA++BwHlAPDcxAAAAiAy7vKEbNbmEErjyQ0eV8OeaKCCBwHkABA4AEAvNnxZRWQfR05uL1CyNGnr6gxo10UFXR7uaFETZW2vUpOTScYxe+rSdXtoc/Xr9+10/C4rV6zepxUACCCVwILFA4DwAAgcAiIWv9kyld/qJrntsqpqlcZiue/mwmujgh4+NV5OC2Lhk9DIJ5fLr9Ej5EP06gnV3I//dV9QkkGAgcMkHAgcAAMnisw30sfZx68INREeX0klt+LonptKtjy0lIXCzHqHmi4dpZ4c2eqGI/mPjfvry8J/FpH87WqaVGy8+Q/FvWt7H1Wfoh09KUbrusV9oZfdrn484C2o0lzxBq0Rj30Vq1v5++eYj9Os399OqF34h8g3BLHs5lHQN0XVzn6Xmjho57/4y+ub6/fRV9S66bn2ZWO+f7jxFXx7foJc/Rss+I1q28Nf2mUTFdXHIH/AGCFzygcABAEAq0L+fXqq/SGXH/0zXFXDLm9UCN+s4/x2iZZvX0NObl9JX+iThWuCue0yKnmyBu2jNy2Wa655cI8SNsVrt5DThBU4K1U9fXEP/4Ldwaev/0/W8nmvEOnAr46/Feq8x1zteIHDJBwKXfCBwAACQIvzbk9ziVaOJHI85Be6d9eNpa/0QNR/faIrQrFnj6Z0wLXBfdjTQN3XZ4Ra4rxrPhGyBY7gVjiWOYZGb9v4Z2rpetsBN05bzcWM7/XRWKHHS5rl0IzVry+JlGi1wzY2n6Lo/7TJb4JovvqtOCNIYN4Hb88xcyl1ziKiziibNe0fNBh4CgfOAwNUMfdw0ACClGOwZ/aYFO809ztefdHW5vw5lsPxZWnXBljDiLDvYFX7ZzR09jvEuxxM+hqhLfz9mptPVO6AmZSRuAifQ5C3nj3vVVOAxEDgP4NfFAABAOrM1hrtCk8WK3ZvVJJBgQgkcv33BGZn1LtRUAwLnEV818lXGAAAA/AbXwCWfUAIHEgsEzkMut/AVvAAAAPzk/5lzv5qUdEay7I08bgJXsiSPJj+zgQoKtmgR+vpM4A0QOAAAACAOBob4fJJdvTBuArdpep6aBHwCAgcAAADEQX0WnkvcBI5fZo9r4BIDBM4naupbqW/A/Y4vAAAAsbHsrdQRg7or4e/OzVTcBA4kDghcAujo7neMs9zZw05Da7drHhNu2istXa55A4MB1zzGnhdufS9cbnPkcbeB23x7+gZd8xh7Xnef45kDjrzRplWx59U3Of/H5y+1uU7b3tXvmsfY87jLxC2P/4dueep8Wzp6XfOuDo848q4qj6sJN19+vZs9b1i5Psee19rZ65qnzvdys/s21p+EbYyJNE/N58c9uOUx9rxe5ceYPe+Sso2FW2ZbV59rHmPPG/RoG1PzG9ucj/sINy2XdcsbCji3MfUaMHueeqd+uGVGso3xTQxqHmOfrqPH+TiPcMtU87t63Y9HTUr9ZSuhBC6gHaJ627uoQw+0wPkLBA4AAEBa8Y25OWoSSDChBG7G67WiCxUClxggcAAAAACIilACx5QUbDGHIXD+AoEDAAAAQFS4CRxIHBA4AAAAaQUe5Jt8IhE4tMD5CwQOAABAWgGBSz6hBK780FFHQOD8BQIHAAAgrfj2/F+pSSDBhBI44+YFK5x3mwNvgcABAAAAICpCCdyFzoCaBHwEAgcAAACAqAglcAYXTh2ipx6fS5Nm7lCzgIdA4AAAAKQVuAYu+bgJnCFv/Cqt7XvPqdnAQyBwAAAA0goIXPIJJXAzlhTS2Su47i1RQOAAAACkFbcu/LWaBBJMKIGzE+hppNzp1kN9gfdA4AAAAAAQFaEELmfKAjp4ql4M8yu1gL9A4AAAAAAQFaEEjihAJ/cW06TcPHEN3MFTjWoB4CEQOAAAAGlFNNfANfcMqUmuDPa0q0lhiWbemUZogXPSWwuB8xMIHAAAgLQilMCd3PoL+krkTSVq3KWn9tCszfvtxUw2Lhkv5sPxwz0XRdrHu5fSlyNKQVfc5z0a1y15XU2KGfF9w1D28ngqUxMj5fLrZt2ohBK43LxFSqTGY0Tyf/Q1Km+zjS93/t92HtZCKyPy/vCGTGwrEtMZrPnRGDnQr+eTnO+a8V+jy8NmkoPyJ75Gny7Xgrhsjkh78cEbxHQvPrhQjPNyd53QBr56UawHI/O1ctNflAkuQOAAAACkP1Ub6J3+i1R2/M80WP6sltBOfztapgnOn9WSAhY4O//Qym4t+LWr7Ny6s0Z+Cnl0zvvLNx+hp/9+hv728iO07AvbRDosiWUXa+ibunhe95gmm41nxKcYn/WINr9d2ievN9E3Xyiisjfn0ze3nRHzXlXZQGVbZ9KqC+YsTXjeHzc2OOb9t6P7tc9HtLEhWvan8bRMW9e/HT0j8n+69TB9Va0taz1/08NivZ9dOp52dhBNmzWetmpl/0P7HNRy/1aylG4t2CW+q0oogROMdNFTU1Pr+rf3qrX1ffA5c1wVuBc3fkaF2/ZrovUZvfaRTHvvQU3eTs0R00rOCrnL/9F39fEByh//DSMzJJ27J9DO30kxy1+6x0zP/9FvzWEWOLEsU+DkfHsjaNyFwAEAAEh/Rg7Ts4ffpa8uv07vbJVixNgFzmhxYx1hgWMx4fhSf/LFV3umugqcFKKLdN3LejOJSNPnHWigpzevoafXzwzZYmW0knFrmGgl1FvgfqhLlzGNMb7xMv+9KMrxeop5b54fdt5cTsxbX79Z+rzUFrjrZt1HszYXCUFjgRNodTbruDUvsx6ibIHLmbmItr9/lAoKtujhVpuJZID4TL/F1pqmClz+E0W06yjRO6VFVMqVyGk/mqD9bbRa5DTe+83X6G/S43UGqGDC16i82Z5mo3Ylrfnzflrz4huaINaayarAUc1zdLTaaoHj+X64JUcTOV4HdyBwAAAAMoCL9NOlM7XPGu3Tal2LtAWOCSdw76wfTydLn6AyWxerMe+fGl26LsJjiNE7L4YWOGfrXrDAhSNI4F6UcvKIi8AZXDeL1103hpqNusDJx7P8Y6feEunyfZhQApeSVD9Hx8r20HtPfI3O60lBAjf+Tvp0mKhw+p0k2yk/06ROTpf/oxvMckZ3qOByIb2jSR8N73HImZP9okWv6Hd30junrNQggeO0WT+UAmfMV+M1m3SGAgIHAAAgrQh1DRxjpAupOf5ns8UtVHlVjOxlQ0pLP3eZ6tMo8/6ydL74fKS0KOS01z22lG6dpZVdskGOKwK3bOl9YvpllT1i3C5wNHJRLmfWr6lL5DpRBW7ni4+I8tNK9fXo4a5aXrZcprHOG8XTPg7TsiX3iXkzXZUbRN6/LZXrydz6ROj6SxeBO/oHXYK+epGK9g+IQb7GTIbsDi3UhrnK+ZMZ3J9jtsSV/s6SKIfAabz2G20eEyzBC6ZWzIfnwYLIWMuWEmcIHJcxWuDEfLX0nfvD3wQCgQMAAJBWhBKKVObpzUVqUorg6A+MinQRuEwGAgcAAACAqIDAJR8IHAAAAACiAgKXfCBwAAAAAIgKCFzygcABAABIK9LtGrhMBAKXfCBwAAAA0goIXPKBwCUfCBwAAAAAogICl3wgcAngcksX1V5up5r6VjMaWrsdZex5HHaa23tc8wJXRxx5w8POF/nZ81o6el3z1Pmq+a2dfa556rSXm7tc8/oGAq55jD2vs0c+sydUXu0V50unLzZ0uM63u3fQNY+x56n5vA5ueYw9j7+bWx7XiVueOt82ra7d8kauXXPkDQauOvLteY1RbGNNYbYxJty0vBy3PF4/e941bf3t2PPauiLfxi41dbrmebWNqdOG28YYex6XtaPu/3ai2cb6PdrGeH92y1O3saGA80WP4ebLxx973tWr7sej5vbIj0d8vHTLGxxKxjY25JrHhJtvT1/kx6PuPvm+hFB5XzWq21ib63w7otnGBiPbxljg7HmjzVcl3LS8bbjlXVW3sTDnPL+2MRV7XnuX/lqPEHmjTcv/J7c8/v/a4f+/IXDqfHm7iXSZvD265anb2IUw25ifJFXgAAAAeMfj//0nNQkkGLTAJZ9UaoHjH6nKbyfPSJjADQw5W0QAAAB4C66BSz4QuOSTSgLHcIsdt057TUIEjldcbT4FAADgLRC45AOBSz6pJnBMY1sP9fZ7K3G+CxxfN8DXjgAAAACZDgQu+aSiwPmB7wIHAAAAZAsQuOQDgQMAAJBW/H7z82oSSDAQuOQDgQMAAJBW4Bq45AOBSz6pLHAjI9c8uxbOV4Hr6nU+RwUAAIB//Pj56WoSSDAQuOSTygLH8HPjvMBXgVMfpgoAAABkMhC45JPqAufVw359FbjAVeeTyiMlZ0oe2Z95zeMcs4sbg9LKr1glZ0+VaSUX9YRLe81yDrT0onPW6K55soyIeXtFmjmuxa5LVtlYMdYhZ8pSM63p0Bbn+nK+vnyDPX/Mowu2YUmjuW7W87T1tKmLqMN4APdIK00S5eZSvfOh3A4OrsyjPS3a/+uTQnq+TH/ci63u6vVyvWf0tOkrzGmNtE2nwj8mZtNp+VlfvJRK9JdFlKxcJKadse6QVRAAANIYCFzygcB5QEwCd/EdWvtasUOwmLWfOMcNqZqsi1FHySpzGhYWgSYhxnSTN1bJAY2jazQJWWlJAwucISl2WDa8kDcmlMDlTFkUnKYIHFEt5fzxgPbZTzkzX9XTNFlbd0IMGZ9WWqsmWLJcyRJD/upDzNcJr4NZb8yl4PLG+vL/yBA9I222/v3cyFlSJj7X5hrlqsz/wfa54acFAETG1I3PqUkgwUDgkk+qC5xX+CpwsbBpui46uYWOdFXgjNahGbqYhZQteyuSrQUqZ8oqet4mHPYWOHsrX8h5hoCna1ITFYz5OwVODocXOE1O96yiyXq9SKwWuCbze1lpRoueJaaNIefr4MpeOmtvpTu2hc62d1HBnDw6qqfzem7Xxk9q9WrUk5E2msAtFPn9wevRc0IT0y3ONABATOAmhuQDgUs+ELgkYYmOUwhUgWOx4hamSl0uQsqW3gJXuXGBLbHKnL8hJvG2wAU6w3cfMsb3iUXgggXM1gKXa8iPTDNaJJloBG4G14nZwmfjk0KzDsz1VASOGU3gKjfOpZPcumr/PwZqtfW3umMBAPFx759mqkkgwUDgkg8ELilUmWLCJ3yD8kNHaeErRzUBsERJSkWtJR0tZZQzZwudLC220swu1H4qaZFJ3NUqpm0vo9lvSL2JV+AiIZTALczVBLT0VW29i800vr6soGCLCAtVwLTxP+7Q6uWQrWtYClzg7xtoYYnsX+fvOmP9ATq4cQXNeK3WnFqFr33jafhauIM9emJNMZWfqafFM61r8NZO1/LPNNLaOXlU3udMy8ndoJdyQavv3LxFjnrmLlv+33IAAEAmAIFLPqkucJebu9SkmPBV4K4l4RVaHT322x9SH9/XdyRAvTEuorc9eCML9ESWBgAA2QgELvmkusBl7k0MAAAAYgLXwCUfCFzygcB5AAQOAAASBwQu+UDgEsuY62+JKlIBCBwAAAAH9+XPUpNAgoHAJZaSAx8GSZpbfP/eX6qTpzW+ChwAAACQTUDgEo8qam6RaUDgAAAAAI+AwCWen/0qN0jW1Nixa486WdoDgQMAgAwB18AlHwhcclCFTY1Uon8wxkdDKEDgAAAgQ4DAJYf/9cBvg4QhFcUhkwnXCpdqrW+4iQEAAICDiS88oSaBBKFKA8d137hDLQZ8RK1/I1INCBwAAACQIux7vyzlxSHTCXVHaireeQqBAwAAAFIIuzj8ec1f1GyQAFSBy2R8FbjhkcS/SgsAALIVXAOXXOytcCA52Fvhvn/vA2p2RuGrwAEAAEgcELjkw+Lwp9UFajJIINki0RA4AAAAAGQMfEdqqt156gcQOABAQujtH6LLLd3i+ILopIbWbuob8OZ5UMCdHt7umruC6j9Torm9l64Oj6hfO2kc//Q0vfTyK+J5eNkcL6zfKLpzQ4GbGAAAaUF7d7+QlWvXcE2sSuDqCNU3eXO8BU46ugeyZrvjHwJ83k6myG3auiPoBgKEjIem5jnqCgIHAEh5BoauCkkB4bnU3EXDI6gnrxjQzmPJlJlk0dbVryYlhP/z/74tSFoQwTEwMCjqCwIHAEhpWjp6cSd6FPDrdbp75QEexE5LR19WtLq5wftdor5/d09vkKQgwgfT1tWn1GRsQOAAAL7AJ1IQHZebu9UkECWtndjuvDqHj4YqJ4jR49e5j6vVGDO+ChwAIDvBSTQ2uMWSL7oHsdGC7U7A1/8lAlVOEJGFV0DgAACeg2NI7PD1cCA2sN1ZdPf5/0NAFRNEZFH95QW1KmMCAgcA8By++w/EBo6/sdPY1qMmZS2JqAtVTBCRxVN/XKlWZUz4KnDZeBcQAIAFzueTR3MJ3Txugpo6Cpe0g+cCNTFqOg+uiGHZkePV8TcbiVdaCuZMlifZm8aZaTzObJ4ygW6estNMv1vbBm4eN9kcj5byZXJ+dYWTzGV4Sbx1EQmqmEQc276gwb5BMyqPvC3Sy0Xj84Xg8npw2c0h0qOL1URdFSHSjZgkv9xwN827z0qf9tJBGuTL+ge7afXsCSGmizyeXJQGAoebGADITvwWuIIJ2oHwpu/RMTVDQZSbsFUfu6SdcFc78qNm2Dq5+IVXx99sJB5pmfct7f96zxIx3HRkK4258UkxbMi6fVu6+0Zt+MaJcsIYKZ0j51e37TFffhDEUxeRoopJxPHmBarbt4CmzVlAy4tKiO+9LrjrFiqtZ6H7Iri8Hsy2EOnRRTiBk/+H5XMeo81HWszvuK1G3h1evmM9rd4vuz+r33wsxPSRBQQOAJCy+C1wfBCsJu1AP+eQI33RgiWUt2C9OCEQtdDdfFL+1iQtTZ6Y8xa8bZat3LeVpi1YTU3GkzuaD9G2Ku3A/OFWmvhQ6Ja6G7Tl3qCddHj5fuHV8TcbiUda+H866U2r6/+9fQfF52p92zEEbrB6kyZveiuNHW37EdtZ+xdU2swJg7RcG580W05v8F7halr+5hemwFHV2+b2yYhptKiO836MeOoiUlQxiTg0gat+0za+ooI6j2j1oslRdfVBGvPLTVT9qWyVG3P9Y1qa/OHEsMC9d/yCJlMrzOl5vK7+Ar1XsESMG+Udw0+/rQ9bAvfdFQcdZacdtKRNjIt9fb1I23yXtb4T912K6/tD4AAAKYufAidOfL+UXVl8MGzS03nYgIeXV6ktcJzOYjYo8lfXyLTv8kF1pnayrtuqyZ4hbl84pmN4mmkH+QR/yLEsr/Hq+JuNxCstQvj1k+zmamn2d+j/a7Et6Xkh4e2HtysxXYtDyoxuOc6/u1C24Ijtjrexg9YPAvu8J3Er311SHmIh3rqIBKM+og5N4GhQ70LVf0BxfWwT+6QUqkpOb5d1xa1zRt2w6BnDLIHTdpym1Xp+nZ7P8HEi70NNyIblvI9pQjz4qSbfusAda9cKDfJlFdZ6iS7cYbleBmJd+VP9DnHEsvyXzPnHg68CBwDITvwUOHEQ/A5ffySvQ7mjkH8Nh5aqkAJXL0+0BkIIr39SnIDlvJhLToFreJvG3LOamppbtCgR04vrYXwAx9/Y8UpaBptlNx7jEDhtm1h9nyZh+aftxSW6wJmj+6RoyGCBk7LAksGYLXCmwDm3YXltXOxdq17VRThUMYk4bF2ospVLptsFjoNp2m/lM0YXKmO04tlhgeMWUJY1ruvNd62mys36/1BMa11Goa6XvAbPkjpRZkVFcNmHVtOut+VxIJaAwAEAUhbfBK5hpzgAcvcWx65nrZMcpxtwN9SuaheB0w/Q5bqATeNWFy4TRuCMC83tUWCciT0Gx9/YiUda+H96zCblPM7/YlXgjLwgibMLXLPs/jOwt8BtbpBp4pq7MC1wYnk3hu7Kj4R46iJS1H0i4lC7UPWwCxy3mFG73B8n6fmMKnAsa6v1NKMFbsxq/t9Y3aHUZ+8alS1wddzINui8YWLiHl6ebKFXjyudx9eb5VTRizYgcACAlMUvgVvOXSXTS2wpLfKAqp14jy2bqA1/Tz9I3iNym3ZMFeP/8h15V6FxF2rpnHscB1RxxAsjcA6UlhavwfE3duKRlmP5uqTfOE5+3ia3lVACR+0HRRmHxDm2i9Nyu7vduFtRbn8Ftrsab7hNn59N4KqVHwrVcbTyxlMXBkcqTqpJDuzrGlWMKnAsT1KkCqqEaYlhRhW4Au5r5W7PYS6lUWUXaVurZr38n9mvgRPl2503NDj3Pl3mHg0+FhhSGUukhcAl6n1sAIDUwi+Bywa8Ov5mI15IS6bgRV3YpePjT06o2UFigogscBMDACBlgcDFjlfH32zEC2nJFLyoC1U8fvO7vLD5iMgCAgcASFkgcLHj1fE3G/FCWjKFsXeMDxIHr+InEx8Sy1DTEZEFBA4AkLJA4GLHq+NvNgKBszhf30Q9vb1xhSoeHI/NXSTyGDUPEVks/tM65b8VG74KHAAgO4HAxQ6Ov7EDgbPwoi7s0nGuJvgF7KqYICKLtLiJAQCQnUDgYgfH39jxQloyBS/qgmUjlLgZqGKCiCwgcACAlCU9BS7Ew1lDsGnhXMpZF3xHnlfg+Bs7XkhLJOTmLXLEyc3OcW1NaJN9E7lSpuTLeQRsRYx0Mbw5sm0xHImoC1VM/IqVB87R4eNafHyKxmnjG8vPmXlrPgg9HCpe/9h6ZMj83VX68E+o4vM62rPtL0Hl/QoIHAAgZUkngds1z7izLjIpm13cqCZ5Co6/sZMIaTH5pJDq9cGj65x3Z7LArf3ENnppLx21jTI5816lhSXiibBE7WW0fetSMTi74KgnPxASUReqmPgVBR/XmcOHPz9MLF1Tv3ELfX1+Ga38lUzn4V37DClT4y9UcbyCPvhc5ld8fo6K9Hlu/ER+fvuFCpr/DXU6fwI3MQAAUpawAqedrIrOycHydYuopGCvHNFOiJXaR85K+YJ6PileGCHqKFklTpQLp8gWiguvyZaLHH3cPr0T/eSo8XzuXOKTqrz0Wpt2+qtmXiiBy1lSZi5PjK+yTr+GwM3YWis+L7y/RXyuncLL0MrmbpCfxvTa9911ySpPNcVUHuZF5V4df7MRL6TF2P6K5sjtwvh/5uv/XxNF4KwWth0USuAmKy1wOfP2muI3I6+Y6oulwIk8CJwjWOBe332Ydn1wjl5flivS5u+pozUPyvz/2lJF88ffQr/YYgnc158to8d4+BtWy5ohcMY8+ZNl7hcTZ9Gek3X07RDL9iMgcACAlCWswNlOfMzR9Qvo+YJiqizeIFopDEEyWzX08jnTV1BBwRYRHTw+RQqbfXon1knw6Bqel9VyZkzLhBQ47eRqX17B61aXlrF+xgm695MtNHvlFnp+in7CnyeF0lrGCSFwT63S56XFSX6RtgteHX+zkfilxRKv+jekUBn/z7X6/9ck7hY4nm8V0UiV2D4gcO5hb4EzYs8LubTnc13Cjp+SglfOove+Wabib6/Sor9Z04YSuMNG2m/fpdefC162HwGBAwCkLGEFjvpp8irZyvHU1BU0WW/hOLhqQViBO7hSjhct1Fu6dEGyT081ZQ45OngloJ0guyhnTjG5CVzJktACx8tr4qa+zip6vqzfzFMFbtN0Of3kUQQuZ6Zcz8qtK8yWwFB4dfzNRryQlhm5K8SnsV35K3BEi/XtDwLnHqrAjVvG3ag8nEsVB3aY6fYWOA6Wtw+2PW+OC4F7XJY35vlfRXKaAk3+xtum9TPmL1mlVmVMQOAAAJ4TXuAkHe2WFNmHw+FWzp5e4mjdClCveOFheHrbre5WB4F+x4XmbrhOrxBJOa+Ov9mIV9IS6Bz9/5TqeFUX4VDFJF3jhxNnBaX5GbiJAQCQsiTi5JGp4PgbO01t4do2s4tIfkTFiyomiMhi+Qvr1aqMCQgcAMBzcAyJHdRd7NQ3pX/LmVe0dYVurfYSVUwQkcW7JaVqVcYEBA4A4DmXmnEijZXWzjC3qIKwQOAkg0NXaSgBlzCpYoKILGrqW9WqjAlfBQ7XwAGQvTS3ozsrWiAg8dPcge0uUduRKiaI0eN3j8+DwAEAUpu2zj66OjyiJgMXegeGqLd/SE0GUcJdh9m83SX6h5MqKIjwwUDgAAApz6UEtQSkO9zlhZYj70hUC1Qq0jcQyX3T3lH6ofFID8Ro8dBU+cgYCBwAIC3g48m1a9fUZKATuDpC7d3+X3CebXh1HksXevqH6EpLt5qcEBoam4NkBeGMwle2q9UWN74KHAAAGHDLQGNrjzi+IDqpqa1HtLwBfxHbXVvmbndtnf00MpI6P5C+unSF3nj7Pdq6462sjm0736YTp/jlgP4BgQMAAAAASDMgcAAAAAAACaKty5tHBUHgAAAAAAASBG5iAAAAAABIMyBwAAAAAABpBgQOAAAAACBL8VXgRvDsJwAAAAAAz/FV4AAAAAAAgPdA4AAAAAAAEoCXD12GwAEAAAAAJIALl9vUpJjxXeC8XFkAAAAAgHSlub1XTYoZ3wWOuXAJEgcAAACA7KXuSjtdu3bNs0iIwF29OkItHd5ZJwAAAABAqqLKlh+REIEDAAAAAMgGVNHyKyBwAAAAAAAeYBesrt4B8UIDVbxGi5GRkYgiaQLHK9nc0UtXWrod6X0DQ3S5ucsMFXvewNBV1zyet1ueOt/u3kHXPCbctF09A655/CBje97V4RFHvj2vvavfNU+dL5d1ywtcHXHkqQ9TtufxxuWWp85Xze/uG3TNu9zinJYv2nSb74C2vbnlMfY83jbc8hrbehx5ja3drvPt7fdmGxtt2sGA+7StnX2ueep8O8NtYyORb2Md3d5sY4w9j/dltzx12qHAsGseY88Lt41diWIb6x8MuOYx9ry+gYBrnrqNNYTZxhh7XnO7c1o+7rlN29MX+fGI69MtL9W3MTWf18EtT52Wv5tbXjTbGNe1W556buL/odt8o9nG1PxweWr+wKD79qleHM/7iNt8ed9yy2PseYnYxphw0/J25ZbH26M9T31Mhz3Pq22Mj+32PFXA+rRzjJoWi6CNFkkTOAAAAACAdEaVMzVU6YokhocjCwgcAAAAAECEqJLmFqqYxSJp4QICBwAAAAAQAaqkuUU0wnb16nDoGA4fEDgAAAAAgFFQJU0NVdpCiZsqZ4GrV8PGUCDgGhA4AAAAAIAwqLKmhpu4PffndTTm+lt8CQgcAAAAAEAYVGGLRN5U4fI6IHAAAAAAAGFQpS2cvO3e+36QbPkR/z+GaEw8kQDMTgAAAABJRU5ErkJggg==>