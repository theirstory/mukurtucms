<?php
/**
 * @file
 * TheirStory API client and the normalized "package" format.
 *
 * Both directions of the sync share one format. Pulling from inside Mukurtu
 * fetches a story from the TheirStory API and normalizes it; TheirStory's
 * "Sync to Mukurtu" pushes the same package to /theirstory/api/sync.
 *
 * Package (schema "theirstory-mukurtu/1"):
 * @code
 * {
 *   "schema": "theirstory-mukurtu/1",
 *   "story": {
 *     "id": "6474e77c...", "title": "...", "description": "...",
 *     "record_date": "2023-05-29T17:57:16Z", "duration": 4462.1,
 *     "url": "https://theirstory.io/...", "project": {"id": "...", "name": "FOSSDA"},
 *     "participants": ["Tony Wasserman", "Bryan Behrenshausen"],
 *     "tags": ["unix", "osi"],
 *     "index": [{"start": 297, "title": "...", "synopsis": "...", "keywords": ["..."]}],
 *     "transcript": {"paragraphs": [{"start", "end", "speaker"}], "words": [{"start", "end", "text"}]},
 *     "media": {"type": "video", "playback_id": "...", "mp4_url": "...", "hls_url": "...", "poster_url": "..."},
 *     "thumbnail_url": "https://... (optional poster; used for audio-only stories)"
 *   }
 * }
 * @endcode
 */

define('THEIRSTORY_PACKAGE_SCHEMA', 'theirstory-mukurtu/1');

/**
 * Calls the TheirStory API. Returns decoded JSON or throws.
 */
function theirstory_api_request($path, $method = 'GET', $body = NULL) {
  $base = rtrim(variable_get('theirstory_api_url', 'https://node.theirstory.io'), '/');
  $token = variable_get('theirstory_api_token', '');
  if (!$token) {
    throw new Exception(t('No TheirStory API token is configured.'));
  }
  // TheirStory expects the raw JWT, without a "Bearer" prefix.
  $options = array(
    'method' => $method,
    'timeout' => 60,
    'headers' => array('Authorization' => $token, 'Accept' => 'application/json'),
  );
  if ($body !== NULL) {
    $options['data'] = drupal_json_encode($body);
    $options['headers']['Content-Type'] = 'application/json';
  }
  $response = drupal_http_request($base . '/' . ltrim($path, '/'), $options);
  if ($response->code < 200 || $response->code >= 300) {
    $msg = isset($response->error) ? $response->error : '';
    throw new Exception(t('TheirStory API @method @path failed: @code @msg', array(
      '@method' => $method, '@path' => $path, '@code' => $response->code, '@msg' => $msg,
    )));
  }
  return drupal_json_decode($response->data);
}

/**
 * Lists the projects the token can see.
 */
function theirstory_api_projects() {
  $data = theirstory_api_request('projects');
  return isset($data['projects']) ? $data['projects'] : $data;
}

/**
 * Lists folders in a project.
 */
function theirstory_api_folders($project_id) {
  $data = theirstory_api_request('projects/' . rawurlencode($project_id) . '/folders');
  return isset($data['folders']) ? $data['folders'] : $data;
}

/**
 * Lists story summaries in a project (root) or a folder.
 *
 * @return array
 *   Story arrays with at least _id and title.
 */
function theirstory_api_list_stories($project_id, $folder_id = NULL) {
  if ($folder_id) {
    $data = theirstory_api_request('folders/' . rawurlencode($folder_id) . '/findall?pageSize=500');
    $stories = array();
    foreach ($data['story_ids'] as $sid) {
      try {
        $stories[] = theirstory_api_story($sid);
      }
      catch (Exception $e) {
        // Deleted stories can linger in folder listings; skip them.
        watchdog('theirstory', 'Skipping story @sid: @msg', array('@sid' => $sid, '@msg' => $e->getMessage()), WATCHDOG_NOTICE);
      }
    }
    return $stories;
  }
  $data = theirstory_api_request('projects/' . rawurlencode($project_id) . '/stories?page=1&pageSize=500');
  return $data['items'];
}

/**
 * Fetches one story.
 */
function theirstory_api_story($story_id) {
  $data = theirstory_api_request('stories/' . rawurlencode($story_id));
  return isset($data['story']) ? $data['story'] : $data;
}

/**
 * Fetches the transcript of a story (keyed by story id).
 */
function theirstory_api_transcript($story_id) {
  try {
    $data = theirstory_api_request('transcripts/' . rawurlencode($story_id));
  }
  catch (Exception $e) {
    return array('paragraphs' => array(), 'words' => array());
  }
  $t = isset($data['transcript']) ? $data['transcript'] : $data;
  return array(
    'paragraphs' => isset($t['paragraphs']) ? $t['paragraphs'] : array(),
    'words' => isset($t['words']) ? $t['words'] : array(),
  );
}

/**
 * Fetches a story and its transcript and returns a normalized package.
 */
function theirstory_api_fetch_package($story_id) {
  $story = theirstory_api_story($story_id);
  $transcript = theirstory_api_transcript($story_id);
  return theirstory_normalize_story($story, $transcript);
}

/**
 * Converts a TheirStory API story into a package.
 */
function theirstory_normalize_story(array $story, array $transcript) {
  $id = $story['_id'];

  $participants = array();
  foreach ((array) (isset($story['participants']) ? $story['participants'] : array()) as $p) {
    $name = trim(is_array($p) ? (isset($p['name']) ? $p['name'] : (isset($p['full_name']) ? $p['full_name'] : '')) : (string) $p);
    if ($name !== '') {
      $participants[$name] = $name;
    }
  }

  $tags = array();
  foreach ((array) (isset($story['tags']) ? $story['tags'] : array()) as $tag) {
    $title = trim(is_array($tag) ? (isset($tag['title']) ? $tag['title'] : '') : (string) $tag);
    if ($title !== '') {
      $tags[drupal_strtolower($title)] = $title;
    }
  }

  // Description: the story field, else the metadata field.
  $description = isset($story['description']) ? (string) $story['description'] : '';
  if (!empty($story['metadata_fields'])) {
    foreach ($story['metadata_fields'] as $field) {
      if ($field['key'] === 'description' && !empty($field['value']) && $description === '') {
        $description = (string) $field['value'];
      }
    }
  }

  // The API returns these in no stable order; sort so re-syncs are no-ops.
  natcasesort($participants);
  natcasesort($tags);

  $project = array('id' => '', 'name' => '');
  if (!empty($story['project'])) {
    $project = is_array($story['project'])
      ? array('id' => $story['project']['_id'], 'name' => $story['project']['name'])
      : array('id' => $story['project'], 'name' => '');
  }

  return array(
    'schema' => THEIRSTORY_PACKAGE_SCHEMA,
    'story' => array(
      'id' => $id,
      'title' => trim(preg_replace('/\s+/', ' ', $story['title'])),
      'description' => $description,
      'record_date' => isset($story['record_date']) ? $story['record_date'] : NULL,
      'duration' => isset($story['duration']) ? (float) $story['duration'] : NULL,
      'url' => 'https://theirstory.io/projects/' . $project['id'] . '/stories/' . $id . '/hub',
      'project' => $project,
      'participants' => array_values($participants),
      'tags' => array_values($tags),
      'index' => theirstory_normalize_index($story),
      'transcript' => array(
        'paragraphs' => array_map('theirstory_pick_paragraph', $transcript['paragraphs']),
        'words' => array_map('theirstory_pick_word', $transcript['words']),
      ),
      'media' => theirstory_normalize_media($story),
      // TheirStory's own poster frame (a presigned URL; fetched once at import).
      'thumbnail_url' => !empty($story['thumbnailURL']) ? $story['thumbnailURL'] : NULL,
    ),
  );
}

/**
 * Keeps only the fields of a transcript paragraph we use.
 */
function theirstory_pick_paragraph($p) {
  return array(
    'start' => (float) $p['start'],
    'end' => isset($p['end']) ? (float) $p['end'] : NULL,
    'speaker' => isset($p['speaker']) ? trim($p['speaker']) : '',
  );
}

/**
 * Keeps only the fields of a transcript word we use.
 */
function theirstory_pick_word($w) {
  return array('start' => (float) $w['start'], 'end' => (float) $w['end'], 'text' => (string) $w['text']);
}

/**
 * Picks the most recently updated index and flattens its segments.
 */
function theirstory_normalize_index(array $story) {
  if (empty($story['indexes'])) {
    return array();
  }
  $indexes = $story['indexes'];
  usort($indexes, function ($a, $b) {
    $pa = (isset($a['title']) && $a['title'] === 'Index') ? 1 : 0;
    $pb = (isset($b['title']) && $b['title'] === 'Index') ? 1 : 0;
    if ($pa !== $pb) {
      return $pb - $pa;
    }
    return strcmp(isset($b['updated_at']) ? $b['updated_at'] : '', isset($a['updated_at']) ? $a['updated_at'] : '');
  });
  $segments = array();
  foreach ($indexes[0]['metadata'] as $m) {
    $keywords = array();
    if (!empty($m['keywords'])) {
      $raw = is_array($m['keywords']) ? implode(',', array_map(function ($k) {
        return is_array($k) ? reset($k) : $k;
      }, $m['keywords'])) : $m['keywords'];
      foreach (preg_split('/[,;]/', str_replace('*', '', $raw)) as $k) {
        if (($k = trim($k)) !== '') {
          $keywords[] = $k;
        }
      }
    }
    $segments[] = array(
      'start' => isset($m['time']['start']) ? (float) $m['time']['start'] : 0,
      'title' => isset($m['title']) ? trim($m['title']) : '',
      'synopsis' => isset($m['synopsis']) ? trim($m['synopsis']) : '',
      'keywords' => $keywords,
    );
  }
  return $segments;
}

/**
 * Picks the story's public Mux media.
 *
 * Order: a video asset in muxAssets; else the story's "transcoded" stream
 * (recordings made in TheirStory keep their video there, as HLS only, with
 * no MP4 rendition); else an audio asset. HLS plays everywhere through Mux
 * Player; mp4_url is set only when Mux has a static rendition.
 */
function theirstory_normalize_media(array $story) {
  $media = array('type' => 'video', 'playback_id' => NULL, 'mp4_url' => NULL, 'hls_url' => NULL, 'poster_url' => NULL);
  $video = $audio = NULL;
  foreach ((array) (isset($story['muxAssets']) ? $story['muxAssets'] : array()) as $asset) {
    if (empty($asset['playbackId']) || (isset($asset['status']) && $asset['status'] !== 'completed')) {
      continue;
    }
    if (isset($asset['type']) && $asset['type'] === 'audio') {
      $audio = $audio ?: $asset;
    }
    else {
      $video = $video ?: $asset;
    }
  }
  if (!$video && !empty($story['transcoded']) && preg_match('#^https://stream\.mux\.com/([A-Za-z0-9]+)\.m3u8#', $story['transcoded'], $m)) {
    $video = array('playbackId' => $m[1], 'type' => 'video');
  }
  $asset = $video ?: $audio;
  if (!$asset) {
    return $media;
  }
  $pid = $asset['playbackId'];
  $media['type'] = $video ? 'video' : 'audio';
  $media['playback_id'] = $pid;
  $media['hls_url'] = 'https://stream.mux.com/' . $pid . '.m3u8';
  $media['mp4_url'] = !empty($asset['url']) ? $asset['url'] : NULL;
  if ($video) {
    $media['poster_url'] = 'https://image.mux.com/' . $pid . '/thumbnail.jpg?time=10&width=1280';
  }
  return $media;
}

/**
 * Validates a pushed package. Returns an array of error strings.
 */
function theirstory_validate_package($package) {
  $errors = array();
  if (!is_array($package) || !isset($package['schema']) || $package['schema'] !== THEIRSTORY_PACKAGE_SCHEMA) {
    $errors[] = 'schema must be "' . THEIRSTORY_PACKAGE_SCHEMA . '"';
    return $errors;
  }
  $s = isset($package['story']) ? $package['story'] : NULL;
  if (!is_array($s)) {
    return array('story is required');
  }
  if (empty($s['id']) || !preg_match('/^[A-Za-z0-9_-]{1,64}$/', $s['id'])) {
    $errors[] = 'story.id is required and must be alphanumeric';
  }
  if (empty($s['title'])) {
    $errors[] = 'story.title is required';
  }
  foreach (array('participants', 'tags', 'index') as $key) {
    if (isset($s[$key]) && !is_array($s[$key])) {
      $errors[] = "story.$key must be an array";
    }
  }
  if (!empty($s['media'])) {
    foreach (array('mp4_url', 'hls_url', 'poster_url') as $key) {
      if (!empty($s['media'][$key]) && !preg_match('#^https://#', $s['media'][$key])) {
        $errors[] = "story.media.$key must be an https URL";
      }
    }
    if (!empty($s['media']['source'])) {
      $src = $s['media']['source'];
      if (!is_array($src) || empty($src['url']) || !preg_match('#^https://#', $src['url'])) {
        $errors[] = 'story.media.source.url must be an https URL';
      }
      if (empty($src['key']) || !preg_match('/^[A-Za-z0-9_-]{1,64}$/', $src['key'])) {
        $errors[] = 'story.media.source.key must be alphanumeric';
      }
      if (empty($src['filename']) || !preg_match('/^[A-Za-z0-9._-]{1,128}$/', $src['filename']) || strpos($src['filename'], '..') !== FALSE) {
        $errors[] = 'story.media.source.filename must be a plain file name';
      }
      if (empty($src['content_type']) || !preg_match('#^(audio|video)/[a-z0-9.+-]+$#', $src['content_type'])) {
        $errors[] = 'story.media.source.content_type must be an audio or video type';
      }
    }
  }
  if (!empty($s['thumbnail_url']) && !preg_match('#^https://#', $s['thumbnail_url'])) {
    $errors[] = 'story.thumbnail_url must be an https URL';
  }
  return $errors;
}
