# The join code service

A small Cloudflare Worker that lets two copies of a game in different homes find each other. The host asks for a code and gets five letters. A guest sends those letters, and the two then swap the addresses at which they can be reached. The match itself goes from one to the other and not through here. Only where two routers don't allow that does it go through Cloudflare's relay. A code is forgotten a minute after its host is gone.

`src/index.js` is all of it, and what it answers is at its top. `../lan/far.cpp` is the other end, in the games.

## Setting it up

This needs a free Cloudflare account, and no program on a PC.

1. In the [Cloudflare dashboard](https://dash.cloudflare.com), open **Workers & Pages**, then **Create application**, then **GitHub**, and choose this repository.
2. The name must be `cove-codes`, the root directory `codes`, and the production branch the one that has this folder. The deploy command stays `npx wrangler deploy`. **Save and Deploy**.
3. The page of the new Worker shows its address, which ends in `workers.dev`. The games are built with it.
4. For the relay, open **Realtime**, then **TURN Server**, and create a key. It shows an ID and a secret, the secret only this once.
5. In the Worker, under **Settings**, then **Variables and Secrets**, add both with the type *Secret*: `TURN_KEY_ID` and `TURN_KEY_API_TOKEN`. Keep them out of this repository, which is public.

Without steps 4 and 5 codes work too, but only between homes whose routers allow a direct connection.

## Building a game with it

`CODES_URL=https://cove-codes.<account>.workers.dev ./build.sh` in `boostline/`, and the same in `windows-games/`. Without `CODES_URL` the pages for codes are left out, and there is only same Wi-Fi.

## Costs

The Worker stays within the free plan, which allows 100,000 requests a day. A host asks about once a second in the lobby and every four seconds in a match. The relay is free for the first 1,000 GB a month, then $0.05 a GB. About 40 to 50 MB an hour count for each player who is relayed.

## Trying it out

`npx wrangler dev --local` runs it on this computer. `../lan/tests/run.sh` builds the tests, and `../lan/tests/homes.sh` makes two homes with a router each out of Linux network namespaces (needs root).
