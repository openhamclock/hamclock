# Privacy Policy - HamClock

_Last updated: 01/01/2027_

This policy has six parts: the [iPhone and iPad app](#iphone-and-ipad-app), the [Android app](#android-app), the
[Fire TV (Vega) app](#fire-tv-vega-app), the [Windows app](#windows-app), the [Pebble watch app](#pebble-watch-app)
and the [Roku channel](#roku-channel).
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

Like any internet server, the data server also sees your IP address. If you choose to set your location from your
IP address, the server looks it up. The server keeps logs of requests until they are no longer needed for
the reasons above.

Connections to the data server are not encrypted, so others on the same network could read them.

The app does not send its log or saved settings. Versions before 4.35.2 could, including any HamAlert password in the
settings: when you chose "Post diagnostics" in the lock menu and, up to version 4.35, when the app stopped with a fatal
error. The server keeps these too until they are no longer needed to find and fix problems.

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
- To ask about data on the server, or to have diagnostics from an earlier version deleted, open an issue at the address under
  [Contact](#contact). Issues are public, so leave out private details.

## The Apple Watch app

The watch app works out satellite passes on the watch, and its location stays there, except that Live Spots sends
your 4-character grid square to the data server. If the watch has no location of its own, the iPhone app gives it
HamClock's home location, directly and not through any server, to use the same way. It downloads satellite orbits, space weather and On The Air spots
from the data server over an encrypted connection. Every request also sends a random number made when the app is
installed, the app's version and how long it has been running, to run the service and count installations.

## Children in the iPhone and iPad app

The app is a tool for amateur radio operators and is not directed at children.

# Android app

This part describes the Android app "HamClock" (`org.openhamclock.hamclock`), from the Open HamClock community, for
Android phones, tablets, Android TV and Fire OS devices.

The app has no accounts, no advertising and no tracking, and we do not sell data. To show weather, spots and other
live information it sends requests to HamClock's data server, ohb.hamclock.app, or to another server if you choose
one in the app's settings.

## What the app sends to the data server

| What | When | Why |
|---|---|---|
| Your location: from your device if you allow it, or as you enter it | When it gets weather, lightning and similar data for your area | To get the right data |
| Your call sign, or your grid square | When you use Live Spots | To find spots of your station or area |
| Your call sign, the station you report and your comment | When you send a spot from On The Air | To pass the spot on. Parks on the Air spots go to pota.app, where they are public |
| A random number made when HamClock first runs, the app's version and how long it has been running | With every request | To run the service and count installations |
| Which screens and options you use | With requests, only if you set "Log usage?" in Setup to Opt-In. It is off at first | To see which features are used |

Like any internet server, the data server also sees your IP address. If you choose to set your location from your
IP address, the server looks it up. Our server keeps logs of requests until they are no longer needed for the reasons
above. Other servers have their own practices.

Connections to the data server are not encrypted, so others on the same network could read them.

## Update checks

If "Check for Updates" is enabled in Settings (on by default):

- On Google Play installs, the app uses Google Play In-App Updates (`AppUpdateManager`) to check for and download
  updates through Google Play.
- On Amazon Appstore or sideloaded/GitHub installs, the app periodically requests `/ham/HamClock/version.pl` from your
  configured backend host (trying HTTPS, then HTTP, then the default host) to see if a newer release is available.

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

Settings, saved configurations and downloaded data are stored in the app's private storage. Android backup is enabled
(`allowBackup="true"`), so your device may include app files in its system backups. Deleting the app deletes them from
the device.

## Your choices

- Location permission is optional. Without it, enter a location in Setup. You can change the permission in Android
  Settings.
- Other devices on your local network can open your HamClock only if you turn on LAN access in the app (off by default,
  except during first-run TV setup).
- You can turn off update checks in Settings.
- To ask about data on our server, open an issue at the address under [Contact](#contact). Issues are public, so leave
  out private details.

## Children in the Android app

The app is a tool for amateur radio operators and is not directed at children.

# Fire TV (Vega) app

This part describes the Amazon Vega OS app "HamClock" (`org.openhamclock.hamclock`), from the Open HamClock community.

The app has no accounts, no advertising and no tracking, and we do not sell data. To show weather, spots and other
live information it sends requests to HamClock's data server, ohb.hamclock.app, or to another server if you choose
one in the app's settings.

## What the app sends to the data server

| What | When | Why |
|---|---|---|
| Your location, as you enter it | When it gets weather, lightning and similar data for your area | To get the right data |
| Your call sign, or your grid square | When you use Live Spots | To find spots of your station or area |
| Your call sign, the station you report and your comment | When you send a spot from On The Air | To pass the spot on. Parks on the Air spots go to pota.app, where they are public |
| A random number made when HamClock first runs, the app's version and how long it has been running | With every request | To run the service and count installations |
| Which screens and options you use | With requests, only if you set "Log usage?" in Setup to Opt-In. It is off at first | To see which features are used |

The Vega app does not request device location permission. Like any internet server, the data server sees your IP
address. If you choose to set your location from your IP address, the server looks it up. Our server keeps logs of
requests until they are no longer needed for the reasons above. Other servers have their own practices.

Connections to the data server are not encrypted, so others on the same network could read them.

## Update checks

If "Check for updates" is enabled in Settings (on by default), the app periodically requests `/ham/HamClock/version.pl`
from your configured backend host (trying HTTPS, then HTTP, then the default host) with a `HamClock-vega/<version>` user
agent, and offers a link to the Amazon Appstore when a newer release is available.

## Other services you can turn on

The app contacts these only if you set them up or show their panel. Each has its own privacy practices.

- HamAlert (hamalert.org): your HamAlert user name and password.
- A DX cluster that you choose: your call sign.
- An APRS-IS server: your call sign, your location and the search distance.
- Satellite activations from hams.at: your hams.at API key, if you enter one.
- The Meshtastic map (meshtastic.liamcottle.net): the nodes you look up.
- Radio, rotator, GPS and time servers that you enter, usually on your own network.

## What stays on your device

Settings (`vega-settings.json`), saved configurations and downloaded data are stored in the app's private storage.
Deleting the app deletes them from the device.

The app plays an inaudible local WebAudio tone while HamClock is on screen solely to prevent the TV screensaver from
starting. It does not record audio or access any microphone.

## Your choices

- On first run (before a callsign is set), LAN access is turned on so you can complete Setup from a phone or computer
  on your home network. You can turn LAN access off at any time in the HamClock panel.
- You can turn off update checks in Settings.
- To ask about data on our server, open an issue at the address under [Contact](#contact). Issues are public, so leave
  out private details.

## Children in the Fire TV (Vega) app

The app is a tool for amateur radio operators and is not directed at children.

# Windows app

This part describes HamClock for Windows (the "Windows app"). It comes in two forms, which are the same program: it runs
HamClock and shows it in its own window.

- the **Store app**, "HamClock" from the Microsoft Store
- the **installer**, `HamClock-Setup.msi` from our GitHub releases

What follows is about both, unless it names one.

The Windows app has no accounts, no advertising and no tracking, and we do not sell data. To show weather, spots and
other live information it sends requests to the data server you choose in HamClock Settings: ohb.hamclock.app (the one
we run, used unless you change it), hamclock.com or your own.

## What the Windows app sends to the data server

| What | When | Why |
|---|---|---|
| Your location, as you enter it | When it gets weather, lightning and similar data for your area | To get the right data |
| Your call sign, or your grid square | When you use Live Spots | To find spots of your station or area |
| Your call sign, the station you report and your comment | When you send a spot from On The Air | To pass the spot on. Parks on the Air spots go to pota.app, where they are public |
| A random number made when HamClock first runs, its version and how long it has been running | With every request | To run the service and count installations |
| Which screens and options you use | With requests, only if you set "Log usage?" in Setup to Opt-In. It is off at first | To see which features are used |

The Windows app does not ask Windows or your browser for your location. Like any internet server, the data server sees
your IP address. If you choose to set your location from your IP address, the server looks it up. Our server keeps logs
of requests until they are no longer needed for the reasons above. Other servers have their own practices.

Connections to the data server are not encrypted, so others on the same network could read them.

The Windows app does not send its log or saved settings. Early test builds of the installer did if
HamClock stopped with a fatal error or you chose "Post diagnostics", including any HamAlert password in the settings.

## Other services the Windows app can contact

It contacts these only if you set them up or show their panel. Each has its own privacy practices.

- HamAlert (hamalert.org): your HamAlert user name and password.
- A DX cluster that you choose: your call sign.
- An APRS-IS server: your call sign, your location and the search distance.
- Satellite activations from hams.at: your hams.at API key, if you enter one.
- The Meshtastic map (meshtastic.liamcottle.net): the nodes you look up.
- Radio, rotator, GPS and time servers that you choose in Setup.

Links to other web sites open in your browser. Some, such as the wind map, include the location they are to show.

## What stays on your computer

HamClock's settings, including any passwords you enter, its log and downloaded data are in `%LOCALAPPDATA%\HamClock`.
With the installer, uninstalling keeps them: delete the folder to remove them. With the Store app, Windows keeps them in a folder of the
app's own and deletes them when you uninstall it.

While HamClock is running, other programs on your computer can read its data and control it through its RESTful API,
and so can other devices on your network if you let HamClock through Windows Firewall.

## Children and the Windows app

The Windows app is a tool for amateur radio operators and is not directed at children.

To ask about data on our server, open an issue at the address under [Contact](#contact). Issues are public, so leave out
private details.

# Pebble watch app

The HamClock watch app for Pebble watches runs partly in the Pebble phone app, which downloads its data. It has no
accounts, no advertising and no tracking.

- It downloads satellite orbits, space weather, band conditions and On The Air spots from HamClock's data server,
  ohb.hamclock.app, over an encrypted connection, or from another server you enter in its settings.
- Your location comes from the phone if you allow it, or from a grid square you enter in its settings. Satellite
  passes are worked out on the phone. Live Spots sends the first four characters of your grid square to the data
  server. Every request also sends a random number made when the app is installed, the app's version and how long it
  has been running, to run the service and count installations. Like any server, it also sees your IP address.
- Its settings and the last data it downloaded are kept on the phone and the watch. Removing the app deletes them.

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
