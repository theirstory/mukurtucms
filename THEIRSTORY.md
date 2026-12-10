# TheirStory ⇄ Mukurtu

A local Mukurtu CMS 3 (Drupal 7) site, seeded with the FOSSDA oral histories from TheirStory, plus a two-way sync.

```
docker-compose.yml, .docker/               # php 8.1 + apache + drush 8, MariaDB 10.11
.docker/seed/setup.php, feature.php        # FOSSDA community, protocol, collection, home page, module settings
sites/all/modules/custom/theirstory/       # the Drupal module
theirstory-sync/                           # Node client: what "Sync to Mukurtu" does in TheirStory
```

## Run it

```sh
docker compose up -d --build
# first time only:
docker compose exec web drush si mukurtu -y --account-name=admin --account-pass=admin \
  --account-mail=admin@example.com --site-name="FOSSDA on Mukurtu"
docker compose exec web drush en theirstory -y
docker compose exec web drush scr .docker/seed/setup.php
tr -d '\n' < ~/.ts_token | docker compose exec -T web drush vset theirstory_api_token - >/dev/null
docker compose exec web drush tsi --folder=69de9e3e88c9e67954779ff0   # FOSSDA "Research Portal" (14 interviews)
docker compose exec web drush scr .docker/seed/feature.php            # collection + featured on home page
```

Site: http://localhost:8080 (admin / admin). `drush tss` lists synced stories.

## How the sync works

Both directions build the same **package** (`schema: "theirstory-mukurtu/1"`): story metadata, participants, tags, the latest index (timecodes, titles, synopses, keywords), the word-timed transcript, and public Mux media URLs. Mukurtu turns a package into:

- a **Scald video atom** (provider `theirstory`). On the item page and in the lightbox it plays the story's public Mux stream in [Mux Player](https://www.mux.com/player) (pinned to 3.14.1; override with the `theirstory_mux_player_src` variable), with the TheirStory index as chapters; in listings, grids and carousels it shows a poster with a play/listen badge and duration. The player has **WebVTT captions** generated from the transcript at `/theirstory/vtt/<story id>`. When the sync asks for it, the media file is also **copied into Mukurtu** (see below); without a stream, the item plays that copy.
- **tabs under the player** on the item page (built in `theirstory_ds_pre_render_alter()`):
  - *Metadata*: the Summary and Description fields, moved out of the page column.
  - *Index*: segments with timecode, title, synopsis and keywords. The segment being played is highlighted, and search filters segments and highlights the matching words.
  - *Transcript*: interactive. The spoken word is highlighted and kept in view; scrolling pauses following until *Resume following*. Clicking a word or timecode plays from there, index chapters are listed down the left (the one being read or played is highlighted; clicking one plays from it) and appear as headings in the text, and search finds words or phrases with previous/next. The Transcription field is still saved for site search but not shown.
  - A link to `#transcript` or `#index` opens that tab. The player's own metadata popup (*Video Metadata*) is moved to the bottom of the column, and the player lines up with the top of the metadata sidebar.
- a **Digital Heritage item**: title, summary, description, transcript (clickable timecodes seek the player), people (participants), keywords (tags + index keywords), original date, publisher (project), identifier (story id), and a "View in TheirStory" link. Protocol, sharing setting and category come from the module settings, or from the request.

Items are also added to the collection set in `theirstory_collection` (seeded as *FOSSDA Oral Histories*).

Imports are idempotent. The `theirstory_item` table maps story id → node + atom, and stores a hash, so an unchanged re-sync is a no-op and a changed one updates the same node.

### Pull (from inside Mukurtu)
*Content → Import from TheirStory* (`/admin/content/theirstory`). Pick a project (or paste a project link; TheirStory's `/projects` only lists the token's current organization), pick a folder, tick stories, and choose protocols/category. Configure the API URL and token at *Configuration → Web services → TheirStory*.

### Push (from TheirStory)
The settings page shows a **sync key**. TheirStory calls:

| Call | Purpose |
|---|---|
| `GET /theirstory/api/info` | Verify the connection; returns protocols, categories, defaults, and what's already synced (for a picker in the "Sync to Mukurtu" dialog). |
| `POST /theirstory/api/sync` with a package | Create/update the item. Optional `"target": {"protocols": [nid], "privacy": "any"\|"all", "category": tid}`. Returns `{status: created\|updated\|unchanged, nid, sid, url, media_copy}`. |
| `POST /theirstory/api/sync` with `{"story_id": "..."}` | Ask Mukurtu to pull the story with its own token. |

Auth: `Authorization: Bearer <sync key>`. Invalid packages get a 422 with details. `info` lists the module's `features` (`copy_media`); TheirStory only offers what's listed.

### Media: stream and/or copy
TheirStory's sync dialog offers two ways to get media here, and either or both can be on:

- **Stream**: the package carries a public Mux playback id and Mux Player streams it. TheirStory uploads and recordings are private (signed) in Mux, so TheirStory first makes a public asset for recordings that don't have one (the same as its `publish_media`). The stream URL is unlisted but public; protocols control the item page, not the stream.
- **Copy**: the package carries `media.source` = `{url, key, filename, content_type}`, a presigned link to the file (valid a week). The push only queues it (`theirstory_media_copy` queue, `media_copy: "queued"`); **cron** downloads it into `private://theirstory/media/` (falls back to `public://` if the site has no private file path). Run it now with `drush theirstory-copy-media` (`tscm`). The copy is served at `/theirstory/media/<story id>` to people who can view the item (cultural protocols), with HTTP Range support so the player and transcript can seek. `system/files/...` applies the same check.
- The source URL is left out of the change hash and of the stored package; `key` changes only when the file does, so re-syncs don't download again. A failed copy (`media_status = failed`, `media_error` on `theirstory_item`) is queued again on the next sync. Deleting the item deletes the copy.
- The player streams when there's a stream, otherwise plays the copy in the browser's own player (Mukurtu wraps it in MediaElement); while a copy is still queued it says so.

`theirstory-sync/mukurtu.mjs` is a dependency-free implementation (`buildPackage`, `getSiteInfo`, `pushPackage`, `requestPull`) for the TheirStory backend to reuse. CLI:

```sh
cd theirstory-sync
MUKURTU_URL=http://localhost:8080 MUKURTU_KEY=tsmk_... node sync.mjs --info
MUKURTU_URL=... MUKURTU_KEY=... node sync.mjs <storyId> [...]   # or --folder <folderId>
```

## Notes
- Seed images (`.docker/seed/images/`: `fossda-logo.jpg`, `fossda-logo-square.jpg`, `hero.jpg`) are not in the repo; `setup.php` skips any that are missing.
- Seeded from **production** FOSSDA (project `64f7b952ac45f390f200341f`, folder *Research Portal*). The staging token returned 403 for the staging project.
- Stream choice: a video asset in `muxAssets`, else the story's `transcoded` HLS stream (recordings made in TheirStory keep their video there, with no MP4 rendition), else audio. Mux Player plays HLS in every browser, so all 14 FOSSDA interviews play as video.
- Mukurtu 3 runs on end-of-life Drupal 7; PHP 8.1 prints many deprecation warnings from contrib modules (harmless; `display_errors` is off).
