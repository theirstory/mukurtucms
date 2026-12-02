// TheirStory → Mukurtu sync client.
//
// This is the code TheirStory's "Sync to Mukurtu" action needs: build a
// package from a story + transcript, then POST it to the Mukurtu site's
// /theirstory/api/sync endpoint with the site's sync key. It mirrors
// theirstory_normalize_story() in the Mukurtu module so both directions
// produce identical items.
//
// No dependencies; Node 18+ (global fetch).

export const PACKAGE_SCHEMA = 'theirstory-mukurtu/1';

/** Build a package from a TheirStory story document and its transcript. */
export function buildPackage(story, transcript = {}) {
  const project = story.project && typeof story.project === 'object'
    ? { id: story.project._id, name: story.project.name }
    : { id: story.project || '', name: '' };

  // Sorted: the API returns these in no stable order, and re-syncs should be no-ops.
  const uniq = (xs) => [...new Map(xs.filter(Boolean).map((x) => [x.toLowerCase(), x])).values()]
    .sort((a, b) => a.localeCompare(b, 'en', { sensitivity: 'base', numeric: true }));
  const participants = uniq((story.participants || []).map((p) => (typeof p === 'string' ? p : p.name || p.full_name || '').trim()));
  const tags = uniq((story.tags || []).map((t) => (typeof t === 'string' ? t : t.title || '').trim()));

  let description = story.description || '';
  if (!description) {
    const f = (story.metadata_fields || []).find((m) => m.key === 'description' && m.value);
    if (f) description = String(f.value);
  }

  return {
    schema: PACKAGE_SCHEMA,
    story: {
      id: story._id,
      title: String(story.title).replace(/\s+/g, ' ').trim(),
      description,
      record_date: story.record_date || null,
      duration: story.duration ?? null,
      url: `https://theirstory.io/projects/${project.id}/stories/${story._id}/hub`,
      project,
      participants,
      tags,
      index: normalizeIndex(story.indexes || []),
      transcript: {
        paragraphs: (transcript.paragraphs || []).map((p) => ({ start: +p.start, end: p.end ?? null, speaker: (p.speaker || '').trim() })),
        words: (transcript.words || []).map((w) => ({ start: +w.start, end: +w.end, text: String(w.text) })),
      },
      media: normalizeMedia(story.muxAssets || [], story.transcoded),
      // TheirStory's own poster frame (presigned; Mukurtu fetches it once).
      thumbnail_url: story.thumbnailURL || null,
    },
  };
}

function normalizeIndex(indexes) {
  if (!indexes.length) return [];
  const [best] = [...indexes].sort((a, b) =>
    (b.title === 'Index') - (a.title === 'Index') || String(b.updated_at || '').localeCompare(String(a.updated_at || '')));
  return (best.metadata || []).map((m) => {
    const raw = Array.isArray(m.keywords)
      ? m.keywords.map((k) => (Array.isArray(k) ? k[0] : k)).join(',')
      : String(m.keywords || '');
    return {
      start: Number(m.time?.start ?? 0),
      title: (m.title || '').trim(),
      synopsis: (m.synopsis || '').trim(),
      keywords: raw.replace(/\*/g, '').split(/[,;]/).map((k) => k.trim()).filter(Boolean),
    };
  });
}

// Order: a video asset; else the story's "transcoded" HLS stream (recordings
// made in TheirStory keep their video there, with no MP4 rendition); else audio.
function normalizeMedia(assets, transcoded) {
  const ready = assets.filter((a) => a.playbackId && (!a.status || a.status === 'completed'));
  let video = ready.find((a) => a.type !== 'audio');
  const audio = ready.find((a) => a.type === 'audio');
  const m = /^https:\/\/stream\.mux\.com\/([A-Za-z0-9]+)\.m3u8/.exec(transcoded || '');
  if (!video && m) video = { playbackId: m[1], type: 'video' };
  const a = video || audio;
  if (!a) return { type: 'video', playback_id: null, mp4_url: null, hls_url: null, poster_url: null };
  return {
    type: video ? 'video' : 'audio',
    playback_id: a.playbackId,
    mp4_url: a.url || null,
    hls_url: `https://stream.mux.com/${a.playbackId}.m3u8`,
    poster_url: video ? `https://image.mux.com/${a.playbackId}/thumbnail.jpg?time=10&width=1280` : null,
  };
}

/** Low-level call to a Mukurtu site's TheirStory endpoints. */
async function call(siteUrl, key, path, body) {
  const res = await fetch(new URL(path, siteUrl.replace(/\/?$/, '/')), {
    method: body ? 'POST' : 'GET',
    headers: { Authorization: `Bearer ${key}`, 'Content-Type': 'application/json', Accept: 'application/json' },
    body: body ? JSON.stringify(body) : undefined,
  });
  const text = await res.text();
  let data;
  try { data = JSON.parse(text); } catch { data = { error: text.slice(0, 300) }; }
  if (!res.ok) {
    const err = new Error(`Mukurtu ${res.status}: ${data.error || 'request failed'}`);
    err.status = res.status;
    err.details = data.details;
    throw err;
  }
  return data;
}

/** Verify a connection and get the site's protocols/categories for a picker. */
export const getSiteInfo = (siteUrl, key) => call(siteUrl, key, 'theirstory/api/info');

/**
 * Push one story. `target` optionally overrides where it lands:
 * { protocols: [nid], privacy: 'any'|'all', category: tid }.
 * Returns { status: created|updated|unchanged, nid, sid, url }.
 */
export const pushPackage = (siteUrl, key, pkg, target) =>
  call(siteUrl, key, 'theirstory/api/sync', target ? { ...pkg, target } : pkg);

/** Ask the Mukurtu site to pull the story itself with its own API token. */
export const requestPull = (siteUrl, key, storyId, target) =>
  call(siteUrl, key, 'theirstory/api/sync', { story_id: storyId, ...(target ? { target } : {}) });
