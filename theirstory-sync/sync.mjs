#!/usr/bin/env node
// Push TheirStory stories to a Mukurtu site (what "Sync to Mukurtu" does).
//
//   MUKURTU_URL=http://localhost:8080 MUKURTU_KEY=tsmk_... \
//     node sync.mjs <storyId> [...]        # push specific stories
//     node sync.mjs --folder <folderId>    # push every story in a folder
//     node sync.mjs --info                 # check the connection
//
// TheirStory token: $TS_TOKEN, else ~/.ts_token. API: $TS_API (default prod).
import { readFileSync } from 'node:fs';
import { homedir } from 'node:os';
import { buildPackage, pushPackage, getSiteInfo } from './mukurtu.mjs';

const TS_API = process.env.TS_API || 'https://node.theirstory.io';
const TS_TOKEN = process.env.TS_TOKEN || readFileSync(`${homedir()}/.ts_token`, 'utf8').trim();
const { MUKURTU_URL, MUKURTU_KEY } = process.env;
if (!MUKURTU_URL || !MUKURTU_KEY) {
  console.error('Set MUKURTU_URL and MUKURTU_KEY (Mukurtu: Configuration → TheirStory).');
  process.exit(2);
}

async function ts(path) {
  const res = await fetch(`${TS_API}/${path}`, { headers: { Authorization: TS_TOKEN } });
  if (!res.ok) throw new Error(`TheirStory ${res.status} on ${path}`);
  return res.json();
}

const args = process.argv.slice(2);
if (args[0] === '--info') {
  const info = await getSiteInfo(MUKURTU_URL, MUKURTU_KEY);
  console.log(JSON.stringify({ ...info, synced: `${info.synced.length} stories` }, null, 2));
  process.exit(0);
}
let ids = args;
if (args[0] === '--folder') ids = (await ts(`folders/${args[1]}/findall?pageSize=500`)).story_ids;

let failed = 0;
for (const id of ids) {
  try {
    const s = await ts(`stories/${id}`);
    const story = s.story || s;
    const t = await ts(`transcripts/${id}`).catch(() => ({}));
    const pkg = buildPackage(story, t.transcript || t);
    const r = await pushPackage(MUKURTU_URL, MUKURTU_KEY, pkg);
    console.log(`${r.status.padEnd(9)} ${r.url}  ${pkg.story.title}`);
  } catch (e) {
    failed++;
    console.error(`failed    ${id}: ${e.message}${e.details ? ' ' + JSON.stringify(e.details) : ''}`);
  }
}
process.exit(failed ? 1 : 0);
