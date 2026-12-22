# Signing in and offline

## Signing in

The sign-in page asks for the server address (`books.example.com`; https is assumed
unless `http://` is typed), and the same username and password as the BookOrbit website.
After a successful sign-in the server is saved and shown as a pill. Builds can prefill a
server with `make release SERVER=...`.

Each device gets its own session, listed in the BookOrbit account as "PocketBook
<model>". The password isn't stored. The session's refresh token is, in the app's
database. Signing out ends the session on the server.

![Opening the app, signing in and ending a session, and how each reaches the lists](images/startup-signin.svg)

## Online or not

The app counts as online until a request gets no reply: no connection, a refused one or a
time-out. Any reply means online.

Wi-Fi turns itself off when idle, so before each request the app reconnects it with
`NetConnectSilent()`. If that fails, the app is offline. Only things the user starts, such
as signing in or a download, show the system's Wi-Fi dialog (`NetConnect2()`).

While offline, requests fail at once with "No connection" instead of being sent, and
covers wait.

## Coming back online

The system's `EVT_NET_CONNECTED` doesn't reach the app (see NOTES.md), and polling would
cost battery. So the app checks whether Wi-Fi has connected (`QueryNetwork()`) when the
user taps or presses a key, at most every 3 seconds. It checks the server again once Wi-Fi
has connected. While Wi-Fi stays connected, a tap checks the server again every 30
seconds, unless a check is still waiting for a reply. This matters because the first check
just after Wi-Fi connects can get no reply. The user can also ask, with Reconnect or
Connect (`goOnline()`).

A session refresh that fails offline keeps the session.

![What makes the app offline, what brings it back, and what changes either way](images/online-offline.svg)

## Signed out with no network

The sign-in page shows "Currently offline" in place of the form, with a Connect button
(`goOnline()`) that shows the system's Wi-Fi dialog. It uses `networkConnected`, from
`QueryNetwork()`. The form comes back once the app is online.

A sign-in that gets no reply while the network is up keeps the form and says "The server
didn't reply".

## What changes offline

- A red badge with a crossed-out Wi-Fi sign follows the header's title.
- The header menu has Reconnect (`goOnline()`).
- Every list shows downloaded books only, with the switch for it turned on and disabled.
  Back online, each list goes back to the user's own setting.
- "Find books on this device" is hidden, since it needs the server's library.
- Author and book details show what was last saved.
- Empty lists say why in the middle of the page (`EmptyState.qml`), including when it's
  because the app is offline.

## Lists from downloaded books

QML hands the client the downloaded books (`setLocalBooks()`). Offline, the Series and
Authors views, an author's series and search are built from them:

- Rows built this way have negative ids, no author photos, and only the downloaded books'
  formats. Back online they count as not loaded, so each view fetches the server's rows
  when it next shows.
- Authors already fetched that session are kept, filtered to downloaded books. Authors
  take their id, sort name and photo from the `authors` table if they've been fetched
  before.
- Collections lists the saved collections that have downloaded books.

Set `PBOOKORBIT_OFFLINE=1` to run as though there were no network, for testing.
