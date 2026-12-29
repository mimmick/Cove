# Cove profiles and Google Drive sync (development setup)

This is an opt-in, offline-first household profile system for Cove on Windows
and Android TV. Each device has an active profile; each profile can link to a different
Google account. No Google account is required for
local profiles. The existing My List becomes the **Home** profile.

## What syncs

Profile names, movie/show IDs and names, collections, pinned/hidden status,
watched status, selected season/episode, and last viewing activity.
Continue Watching is derived independently on each device. Local sources,
website addresses, app identifiers, playback clues and artwork remain on the
device. The active profile is device-specific. Anyone using this device can switch profiles. There is no PIN protection.

The original household connection stays with Home. Other profiles keep their
local lists and start disconnected. Each account uses only its own main record
in Drive. Old household records remain in the old account and are ignored.
Update both devices before syncing. Create or select the corresponding
profile on each device before pairing. Disconnect keeps the owner binding
to prevent accidental transfers. Use a new profile for a different account.

In My List, edit a title and select Watch Together, then a second profile.
New progress for that title is saved on both lists until stopped, a profile
switch, or launcher reload. Existing later episodes are preserved. Only
title identity and progress are copied. A partner with automatic merging
enabled syncs when the launcher is online outside My List. Otherwise switch
to that profile to sync manually. This does not synchronize video playback.

The Worker handles Google OAuth and passes data between devices and the
account's hidden Drive application data folder. Its Durable Object serializes
writes per account and temporarily stores encrypted, single-use pairing
tickets. Cloudflare can process titles and refresh tokens at runtime, so use
only a Worker you trust. Official builds use `https://cove-sync.the-lineup.workers.dev`. No permanent public profile, leaderboard, friend list,
game save, or game integration is implemented here. Existing multiplayer
services are untouched.

## 1. Cloudflare account

1. Open [Cloudflare Dashboard](https://dash.cloudflare.com/) and choose your
   existing account (or create a free one).
2. Enable a workers.dev subdomain under Workers & Pages if you do not already
   have one. The official subdomain is `the-lineup`.
3. The Worker must be named `cove-sync`. Its address will be
   `https://cove-sync.the-lineup.workers.dev`.
   Leave your existing multiplayer Worker alone.
4. The configuration uses SQLite Durable Objects, supported on the Free
   plan. Do not enable paid services to test this implementation.
   Free-tier limits apply; see [Cloudflare limits](https://developers.cloudflare.com/durable-objects/platform/limits/)
   and [pricing](https://developers.cloudflare.com/durable-objects/platform/pricing/).

## 2. New Google Cloud project

1. Go to [Google Cloud Console](https://console.cloud.google.com/projectcreate).
   Create a new project called **Cove Sync**.
2. Select that project and open [Google Drive API](https://console.cloud.google.com/apis/library/drive.googleapis.com).
   Click **Enable**.
3. Open [Google Auth Platform](https://console.cloud.google.com/auth/overview).
   Configure Branding: app name Cove, your support email and developer
   contact email. Choose **External** audience and leave it in Testing
   for your first test. Add your own Google account as a test user.
4. Under Data Access, request only `openid` and
   `https://www.googleapis.com/auth/drive.appdata`. No full-Drive scope is
   needed. [Google Drive app data documentation](https://developers.google.com/workspace/drive/api/guides/appdata).
5. Open [Clients](https://console.cloud.google.com/auth/clients) →
   Create client → **Web application**. Name it Cove Sync Worker.
   Enter exactly the following under **Authorized redirect URIs**:
   `https://cove-sync.the-lineup.workers.dev/callback`.
   No JavaScript origin is needed for this server-side OAuth flow.
6. Save the client ID and client secret privately. Do not paste either secret
   into chat or commit the credential JSON to GitHub.

Google Testing status expires Drive refresh tokens after seven days. For
long-running use, move to Production when ready and complete any required
brand/consent verification. Keep the same Google project, otherwise the new
application may not be able to read the existing hidden saves. See
[Google OAuth token lifetime](https://developers.google.com/identity/protocols/oauth2)
and [server OAuth](https://developers.google.com/identity/protocols/oauth2/web-server).

## 3. Deploy from this source checkout

Install a current Node.js LTS on your PC. In PowerShell or a terminal, change
to the repository's `cloud` folder. The Worker imports the shared save
format from the surrounding repository, so do not copy only this folder.

```powershell
npx wrangler login
npx wrangler deploy
npx wrangler secret put GOOGLE_CLIENT_ID
npx wrangler secret put GOOGLE_CLIENT_SECRET
node -e "console.log(require('node:crypto').randomBytes(32).toString('base64'))"
npx wrangler secret put SESSION_KEY
npx wrangler deploy
```

Paste the Google values when Wrangler prompts. Paste the output of the Node
command as SESSION_KEY. Keep the key in your password manager; replacing it
invalidates existing device sessions. Do not add it to wrangler.toml.
Use the same Worker URL on each device. To self-host a development build on another subdomain, update the endpoint constants in the shared profiles.js and both native ProfileCloud implementations before building; ordinary builds only allow the official endpoint. Keep the project's Cloudflare
observability/request logging off for this private data path.

## Recovery and sign-in diagnostics

Cloudflare secrets are write-only in the dashboard. If the existing SESSION_KEY
is still installed, it does not have to be known to use Cove. If it was lost
and must be replaced, generate 32 random bytes with the Node command above,
save the exact value in your own password manager, and set it with
`npx wrangler secret put SESSION_KEY`. Replacing it invalidates existing
pairing sessions; local lists and the Drive data file are not deleted. If the
Google OAuth client secret is lost, rotate it on the existing Google client
and update GOOGLE_CLIENT_SECRET, keeping the same Google project and client ID.

The sign-in page now checks the Worker configuration before redirecting to
Google. If sign-in fails, report only the displayed COVE-… diagnostic code,
never the callback URL, credentials, or pairing code. Start each retry from
the sign-in homepage rather than reusing an old Google callback.

## 4. Pair and test

1. Install a Cove build containing this profile code on both platforms.
   Open Settings → Profiles. Confirm your existing list is still under Home.
2. On a regular phone or PC browser visit [Cove sign-in](https://cove-sync.the-lineup.workers.dev). Windows also offers a button to open this page in your default browser.
   Click Continue with Google. Verify that the consent page requests Cove's
   app-specific data, not all of Drive.
3. Enter the pairing code (full code or 12-character suffix) in Cove → Settings → Profiles →
   Connect Google Drive → Enter pairing code. The code expires after five minutes and is usable
   once. Do not share it. Enter a fresh code for the second device; sign in
   to the same Google account.
4. Compare saves and use Host to merge. Enable automatic merging if desired.
   Add a title on the PC and set an episode. Return to Home/Settings and sync.
   On TV sync, then check My List. Change the episode on TV and repeat.
5. Disconnect the network, edit progress, restart, reconnect and sync.
   Try different collections and removing/re-adding a title, and verify private
   sources stay on their original device.
6. Create a second profile, close playback and switch to it. Check that its
   Continue Watching and My List are separate. Pair a different account and verify that sync
   only affects its own profile. Close any Player playback before switching.
7. Disconnect in Settings if desired. Local lists remain. For Google-wide
   revocation visit [your account connections](https://myaccount.google.com/connections).
   The profile remains associated with the original account to avoid accidental
   upload of one person's history to another Google account.

The cloud file is hidden from the ordinary Google Drive UI. Removing Cove's
hidden application data or revoking access may affect all synced devices.
Keep local copies and do not delete Drive data during the first test.

## Development verification

From repository root run:

```sh
node cloud/test.mjs
node cloud/test-client.mjs
```

These are offline tests with a simulated Drive and native store, not a live
Google/Cloudflare or hardware test. The portable schema includes independent
field revisions and removal tombstones. Simultaneous changes to the same
field group use the newest recorded revision; device clocks should be set
automatically. There is no profile deletion/account transfer UI in this
initial implementation.

Future Line Up integration should use isolated, versioned game-save
namespaces and separate public endpoints on Cloudflare. Do not put public
leaderboard data or OAuth credentials into this My List file.
