# Privacy Policy - HamClock

_Last updated: 12/20/2026_

This policy has two parts: the [iPhone and iPad app](#iphone-and-ipad-app) and the [Roku channel](#roku-channel).
They are different programs and handle data differently.

# iPhone and iPad app

This part describes "HamClock by OHB Team" (the "app"), from the Open HamClock community.

The app has no accounts, no advertising and no tracking, and we do not sell data. To show weather, spots and other
live information it sends requests to HamClock's data server, ohb.hamclock.app, or to another server if you choose
one in the app's settings.

## What the app sends to the data server

| What | When | Why |
|---|---|---|
| Your location: from your device if you allow it, or as you enter it | When it gets weather, lightning and similar data for your area | To get the right data |
| Your call sign, or your grid square | When you use Live Spots | To find spots of your station or area |
| Your call sign, the station you report and your comment | When you send a spot from On The Air | To pass the spot on. Parks on the Air spots go to pota.app, where they are public |
| A random number made when the app is installed, the app's version and how long it has been running | With every request | To run the service and count installations |
| Which screens and options you use | With requests, only if you set "Log usage?" in Setup to Opt-In. It is off at first | To see which features are used |
| The app's log and all its saved settings. These can include your call sign, location and HamAlert password | Only when you choose "Post diagnostics" in the lock menu | To find and fix problems |

Like any internet server, the data server also sees your IP address. If you choose to set your location from your
IP address, the server looks it up. The server keeps logs of requests, and the diagnostics you post,
until they are no longer needed for the reasons above.

Connections to the data server are not encrypted, so others on the same network could read them. Do not use
"Post diagnostics" if your settings hold a password that you want to keep private.

Version 4.35 and earlier test versions also sent the log and settings when the app stopped with a fatal error.
Version 4.35.1 and later do not.

## Other services you can turn on

The app contacts these only if you set them up or show their panel. Each has its own privacy practices.

- HamAlert (hamalert.org): your HamAlert user name and password.
- A DX cluster that you choose: your call sign.
- An APRS-IS server: your call sign, your location and the search distance.
- Satellite activations from hams.at: your hams.at API key, if you enter one.
- The Meshtastic map (meshtastic.liamcottle.net): the nodes you look up.
- Radio, rotator, GPS and time servers that you enter, usually on your own network.

Links to other web sites open in your browser. Some, such as the wind map, include the location they are to show.

## What stays on your device

Settings, saved configurations and downloaded data are stored in the app's private storage. Your device may include
them in its backups. Deleting the app deletes them from the device.

## Your choices

- Location is optional. Without it, enter a location in Setup. You can change the permission in the iOS Settings app.
- Other devices can open your HamClock only if you turn on LAN access in the app, and only from your own network.
- To ask about data on the server, or to have diagnostics you posted deleted, open an issue at the address under
  [Contact](#contact). Issues are public, so leave out private details.

## Children in the iPhone and iPad app

The app is a tool for amateur radio operators and is not directed at children.

# Roku channel

This part describes the Roku channel "HamClock" (the "channel"), published by openhamclock.

## What the app does

The channel shows the screen of a HamClock that you run yourself and lets you send taps to it with your Roku
remote. It connects only to the network address you type in.

## What information is collected

None. The app does not collect, store, transmit or sell personal information. It has no accounts,
analytics, advertising or tracking.

## What is stored on your device

The channel saves one setting, the HamClock address you entered (for example 192.168.1.20), in your App's
local storage so you do not have to type it again. This setting never leaves your device. Removing the app
deletes it.

## Network traffic

The channel opens a connection from your device to the HamClock address you provided, normally on your own home
network. It exchanges the screen image and your taps with that device. The channel does not send data to the
developer or to any other third party.

## Roku

The channel runs on the Roku platform. Roku may collect its own information about your device and how you use
it, as described in Roku's privacy policy. The channel does not send anything to Roku beyond what the platform
itself requires to run an app.

## Third parties

The channel uses no third-party SDKs, libraries, analytics or advertising services. It is an independent
app and is not affiliated with or endorsed by the author of HamClock. HamClock itself is separate software
that you run; its privacy practices are its own.

## Children

The channel is a utility for amateur radio hobbyists and is not directed at children. It collects no
information from anyone, including children.

## Changes

If this policy changes, the updated version will be posted at this address with a new date.

## Contact

https://github.com/openhamclock/hamclock/issues
