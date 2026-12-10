<?php
/**
 * @file
 * "Copy media into Mukurtu": keeps a local copy of a story's media file.
 *
 * A push whose package has story.media.source asks for the file. The push
 * itself only queues it (files can be several GB, far beyond a web request),
 * and cron downloads it into private://theirstory/media. The copy is served
 * by theirstory/media/<story id>, which checks access to the item's node
 * (cultural protocols) and supports HTTP Range requests so the player can
 * seek. The player streams from TheirStory when the package has a public
 * stream, and plays the local copy otherwise.
 */

define('THEIRSTORY_MEDIA_QUEUE', 'theirstory_media_copy');

/**
 * Queues a download of $source for a story unless that file is already here or on its way.
 *
 * @return string
 *   The copy's status: queued, copying, done or failed ('' when no copy was asked for).
 */
function theirstory_media_copy_request($story_id, $source) {
  $row = theirstory_media_copy_row($story_id);
  if (empty($source)) {
    return $row ? $row->media_status : '';
  }
  if ($row && $row->media_key === $source['key'] && in_array($row->media_status, array('queued', 'copying', 'done'), TRUE)) {
    return $row->media_status;
  }
  DrupalQueue::get(THEIRSTORY_MEDIA_QUEUE)->createItem(array(
    'story_id' => $story_id,
    'url' => $source['url'],
    'key' => $source['key'],
    'filename' => $source['filename'],
    'content_type' => $source['content_type'],
  ));
  db_update('theirstory_item')
    ->condition('story_id', $story_id)
    ->fields(array('media_key' => $source['key'], 'media_status' => 'queued', 'media_error' => ''))
    ->execute();
  return 'queued';
}

/**
 * The copy columns of a story's theirstory_item row.
 */
function theirstory_media_copy_row($story_id) {
  return db_query('SELECT story_id, nid, media_key, media_status, media_fid, media_error FROM {theirstory_item} WHERE story_id = :id', array(':id' => $story_id))->fetchObject();
}

/**
 * Where copies are kept: the private file system when the site has one.
 */
function theirstory_media_dir() {
  $scheme = variable_get('file_private_path', '') ? 'private' : 'public';
  return $scheme . '://theirstory/media';
}

/**
 * Queue worker: downloads one file.
 */
function theirstory_media_copy_worker($item) {
  $row = theirstory_media_copy_row($item['story_id']);
  if (!$row || $row->media_key !== $item['key']) {
    // The item is gone, or a newer push asked for a different file.
    return;
  }
  db_update('theirstory_item')->condition('story_id', $item['story_id'])->fields(array('media_status' => 'copying'))->execute();
  drupal_set_time_limit(0);

  $tmp = drupal_tempnam('temporary://', 'tsmedia');
  try {
    if (!preg_match('#^https://#', $item['url'])) {
      throw new Exception('The media URL must be https.');
    }
    $dir = theirstory_media_dir();
    if (!file_prepare_directory($dir, FILE_CREATE_DIRECTORY | FILE_MODIFY_PERMISSIONS)) {
      throw new Exception("Can't write to $dir.");
    }
    theirstory_media_download($item['url'], drupal_realpath($tmp));

    $filename = preg_replace('/[^A-Za-z0-9._-]/', '_', $item['filename']);
    $uri = file_unmanaged_move($tmp, $dir . '/' . $filename, FILE_EXISTS_REPLACE);
    if (!$uri) {
      throw new Exception('Could not move the downloaded file into place.');
    }

    $files = file_load_multiple(array(), array('uri' => $uri));
    $file = $files ? reset($files) : (object) array('uri' => $uri, 'uid' => (int) variable_get('theirstory_uid', 1));
    $file->filename = $filename;
    $file->filemime = $item['content_type'];
    $file->status = FILE_STATUS_PERMANENT;
    $file = file_save($file);
    if (!file_usage_list($file)) {
      file_usage_add($file, 'theirstory', 'node', (int) $row->nid);
    }

    // A different file than before (e.g. the recording changed format): drop the old one.
    if ($row->media_fid && (int) $row->media_fid !== (int) $file->fid && ($old = file_load($row->media_fid))) {
      file_usage_delete($old, 'theirstory');
      file_delete($old);
    }

    db_update('theirstory_item')
      ->condition('story_id', $item['story_id'])
      ->condition('media_key', $item['key'])
      ->fields(array('media_status' => 'done', 'media_fid' => $file->fid, 'media_error' => ''))
      ->execute();
    watchdog('theirstory', 'Copied the media file for story @id (@size bytes).', array('@id' => $item['story_id'], '@size' => $file->filesize));
  }
  catch (Exception $e) {
    if (file_exists($tmp)) {
      drupal_unlink($tmp);
    }
    db_update('theirstory_item')
      ->condition('story_id', $item['story_id'])
      ->condition('media_key', $item['key'])
      ->fields(array('media_status' => 'failed', 'media_error' => drupal_substr($e->getMessage(), 0, 255)))
      ->execute();
    watchdog('theirstory', 'Copying the media file for story @id failed: @error', array('@id' => $item['story_id'], '@error' => $e->getMessage()), WATCHDOG_ERROR);
  }
  // The item page shows the copy's state.
  cache_clear_all();
}

/**
 * Streams $url to the file at $path (never holding it in memory).
 */
function theirstory_media_download($url, $path) {
  $out = fopen($path, 'wb');
  if (!$out) {
    throw new Exception('Could not open a temporary file.');
  }
  $ch = curl_init($url);
  curl_setopt_array($ch, array(
    CURLOPT_FILE => $out,
    CURLOPT_FOLLOWLOCATION => TRUE,
    CURLOPT_MAXREDIRS => 3,
    CURLOPT_PROTOCOLS => CURLPROTO_HTTPS,
    CURLOPT_REDIR_PROTOCOLS => CURLPROTO_HTTPS,
    CURLOPT_CONNECTTIMEOUT => 30,
    CURLOPT_FAILONERROR => TRUE,
    CURLOPT_USERAGENT => 'Mukurtu TheirStory module',
  ));
  $ok = curl_exec($ch);
  $error = curl_error($ch);
  curl_close($ch);
  fclose($out);
  if (!$ok) {
    throw new Exception('Download failed: ' . $error);
  }
  if (!filesize($path)) {
    throw new Exception('The downloaded file is empty.');
  }
}

/**
 * Access callback for theirstory/media/%: whoever can view the item.
 */
function theirstory_media_access($story_id) {
  $row = theirstory_media_copy_row($story_id);
  if (!$row || $row->media_status !== 'done' || !$row->media_fid) {
    return FALSE;
  }
  $node = node_load($row->nid);
  return $node && node_access('view', $node);
}

/**
 * Page callback for theirstory/media/%: serves the local copy, with Range support.
 */
function theirstory_media_serve($story_id) {
  $row = theirstory_media_copy_row($story_id);
  $file = file_load($row->media_fid);
  $path = $file ? drupal_realpath($file->uri) : FALSE;
  if (!$path || !is_readable($path)) {
    return MENU_NOT_FOUND;
  }
  $size = filesize($path);
  $start = 0;
  $end = $size - 1;
  $status = 200;
  if (!empty($_SERVER['HTTP_RANGE']) && preg_match('/^bytes=(\d*)-(\d*)$/', trim($_SERVER['HTTP_RANGE']), $m) && ($m[1] !== '' || $m[2] !== '')) {
    if ($m[1] === '') {
      // Suffix range: the last N bytes.
      $start = max(0, $size - (int) $m[2]);
    }
    else {
      $start = (int) $m[1];
      $end = $m[2] === '' ? $end : min((int) $m[2], $end);
    }
    if ($start > $end || $start >= $size) {
      drupal_add_http_header('Status', '416 Range Not Satisfiable');
      drupal_add_http_header('Content-Range', "bytes */$size");
      drupal_send_headers();
      drupal_exit();
    }
    $status = 206;
  }

  drupal_page_is_cacheable(FALSE);
  if (ob_get_level()) {
    ob_end_clean();
  }
  drupal_add_http_header('Status', $status === 206 ? '206 Partial Content' : '200 OK');
  drupal_add_http_header('Content-Type', $file->filemime);
  drupal_add_http_header('Accept-Ranges', 'bytes');
  drupal_add_http_header('Content-Length', $end - $start + 1);
  // Private to the viewer: protocols decide who may see it.
  drupal_add_http_header('Cache-Control', 'private, max-age=3600');
  if ($status === 206) {
    drupal_add_http_header('Content-Range', "bytes $start-$end/$size");
  }
  drupal_send_headers();

  $fp = fopen($path, 'rb');
  fseek($fp, $start);
  $left = $end - $start + 1;
  while ($left > 0 && !feof($fp) && !connection_aborted()) {
    $chunk = fread($fp, min(1048576, $left));
    print $chunk;
    flush();
    $left -= strlen($chunk);
  }
  fclose($fp);
  drupal_exit();
}

/**
 * Removes a story's local copy (its item was deleted).
 */
function theirstory_media_delete_copy($fid) {
  if ($fid && ($file = file_load($fid))) {
    file_usage_delete($file, 'theirstory');
    file_delete($file);
  }
}
