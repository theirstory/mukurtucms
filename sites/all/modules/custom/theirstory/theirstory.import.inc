<?php
/**
 * @file
 * Turns a normalized TheirStory package into a Scald video atom and a
 * Mukurtu Digital Heritage node. Imports are idempotent: the same story id
 * always updates the same atom and node.
 */

/**
 * Imports (creates or updates) one package.
 *
 * @param array $package
 *   A package as built by theirstory_normalize_story().
 * @param string $source
 *   'pull' or 'push'.
 * @param array $overrides
 *   Optional per-call settings: protocols (nids), privacy, category (tid),
 *   community (nid). Defaults come from the module settings.
 *
 * @return array
 *   array('status' => 'created'|'updated'|'unchanged', 'nid' => .., 'sid' => ..)
 */
function theirstory_import_package(array $package, $source = 'pull', array $overrides = array()) {
  $errors = theirstory_validate_package($package);
  if ($errors) {
    throw new InvalidArgumentException(implode('; ', $errors));
  }
  $story = $package['story'] + array(
    'description' => '', 'participants' => array(), 'tags' => array(), 'index' => array(),
    'transcript' => array('paragraphs' => array(), 'words' => array()), 'media' => array(),
  );
  $settings = $overrides + theirstory_default_target();
  $media_source = !empty($story['media']['source']) ? $story['media']['source'] : NULL;
  // The thumbnail and media file URLs are presigned and change on every
  // fetch; leave them out of the change hash so unchanged stories stay
  // unchanged (the media file's key stands in for its URL). The file URL
  // isn't stored either: it can fetch the file, and only the queue needs it.
  $hashed = $package;
  unset($hashed['story']['media']['source']['url']);
  $json = drupal_json_encode($hashed);
  unset($hashed['story']['thumbnail_url']);
  $hash = hash('sha256', drupal_json_encode($hashed) . serialize($settings));

  $existing = db_query('SELECT * FROM {theirstory_item} WHERE story_id = :id', array(':id' => $story['id']))->fetchObject();
  if ($existing && $existing->hash === $hash && node_load($existing->nid) && scald_atom_load($existing->sid)) {
    // Unchanged, but a copy that failed (or never ran) is asked for again.
    return array(
      'status' => 'unchanged',
      'nid' => (int) $existing->nid,
      'sid' => (int) $existing->sid,
      'media_copy' => theirstory_media_copy_request($story['id'], $media_source),
    );
  }

  $transaction = db_transaction();
  try {
    // Store the package first so the player and VTT callbacks can read it.
    db_merge('theirstory_item')
      ->key(array('story_id' => $story['id']))
      ->fields(array('package' => $json, 'source' => $source, 'synced' => REQUEST_TIME))
      ->execute();

    $sid = theirstory_save_atom($story, $settings, $existing ? (int) $existing->sid : 0);
    $nid = theirstory_save_node($story, $sid, $settings, $existing ? (int) $existing->nid : 0);

    db_update('theirstory_item')
      ->condition('story_id', $story['id'])
      ->fields(array('nid' => $nid, 'sid' => $sid, 'hash' => $hash))
      ->execute();
  }
  catch (Exception $e) {
    $transaction->rollback();
    watchdog_exception('theirstory', $e);
    throw $e;
  }

  $status = ($existing && $existing->nid) ? 'updated' : 'created';
  watchdog('theirstory', 'Story @id @status via @source (node @nid).', array(
    '@id' => $story['id'], '@status' => $status, '@source' => $source, '@nid' => $nid,
  ));
  return array(
    'status' => $status,
    'nid' => $nid,
    'sid' => $sid,
    'media_copy' => theirstory_media_copy_request($story['id'], $media_source),
  );
}

/**
 * Where imported items go by default.
 */
function theirstory_default_target() {
  return array(
    'protocols' => array_filter(array_map('intval', (array) variable_get('theirstory_protocols', array()))),
    'privacy' => variable_get('theirstory_privacy', 'any'),
    'category' => (int) variable_get('theirstory_category', 0),
    'community' => (int) variable_get('theirstory_community', 0),
    'collection' => (int) variable_get('theirstory_collection', 0),
    'uid' => (int) variable_get('theirstory_uid', 1),
  );
}

/**
 * Creates or updates the Scald video atom for a story.
 */
function theirstory_save_atom(array $story, array $settings, $sid = 0) {
  $atom = $sid ? scald_atom_load($sid) : FALSE;
  if (!$atom) {
    // Re-use an atom with this base id if the mapping row was lost.
    $found = db_query("SELECT sid FROM {scald_atoms} WHERE provider = 'theirstory' AND base_id = :id", array(':id' => $story['id']))->fetchField();
    $atom = $found ? scald_atom_load($found) : new ScaldAtom('video', 'theirstory', array('base_id' => $story['id']));
  }
  $atom->title = drupal_substr($story['title'], 0, 255);
  $atom->publisher = $settings['uid'];
  if (!isset($atom->data) || !is_array($atom->data)) {
    $atom->data = array();
  }
  $atom->data['media'] = $story['media'];
  $atom->data['duration'] = isset($story['duration']) ? $story['duration'] : NULL;

  // Thumbnail: a local copy of the Mux poster frame, else TheirStory's own
  // thumbnail (audio-only stories have no Mux poster).
  $poster = !empty($story['media']['poster_url']) ? str_replace('width=1280', 'width=640', $story['media']['poster_url']) : (!empty($story['thumbnail_url']) ? $story['thumbnail_url'] : '');
  if ($poster) {
    $dir = 'public://theirstory';
    $res = drupal_http_request($poster, array('timeout' => 30));
    if ($res->code == 200 && file_prepare_directory($dir, FILE_CREATE_DIRECTORY)) {
      // Name the file by its real type: Mukurtu's EXIF reader fails on a PNG
      // that is called .jpg.
      $ext = strncmp($res->data, "\x89PNG", 4) === 0 ? 'png' : 'jpg';
      $file = file_save_data($res->data, $dir . '/' . $story['id'] . '.' . $ext, FILE_EXISTS_REPLACE);
      if ($file) {
        $lang = field_language('scald_atom', $atom, 'scald_thumbnail');
        $atom->scald_thumbnail[$lang ? $lang : LANGUAGE_NONE][0] = (array) $file;
      }
    }
  }

  theirstory_set_protocols('scald_atom', $atom, $settings);
  theirstory_set_field('scald_atom', $atom, 'scald_authors', $story['participants']);
  theirstory_set_field('scald_atom', $atom, 'scald_tags', $story['tags']);
  theirstory_set_field('scald_atom', $atom, 'field_people', $story['participants']);

  return scald_atom_save($atom);
}

/**
 * Creates or updates the Digital Heritage node for a story.
 */
function theirstory_save_node(array $story, $sid, array $settings, $nid = 0) {
  $node = $nid ? node_load($nid, NULL, TRUE) : FALSE;
  if (!$node) {
    $node = new stdClass();
    $node->type = 'digital_heritage';
    node_object_prepare($node);
    $node->language = LANGUAGE_NONE;
    $node->uid = $settings['uid'];
    $node->status = 1;
  }
  $node->title = drupal_substr($story['title'], 0, 255);

  $summary = $story['description'] !== '' ? $story['description'] : theirstory_auto_summary($story);
  theirstory_set_field('node', $node, 'field_summary', truncate_utf8(strip_tags($summary), 255, TRUE, TRUE));
  theirstory_set_field('node', $node, 'field_description', array(
    'value' => theirstory_build_body($story),
    'format' => theirstory_html_format(),
  ));
  theirstory_set_field('node', $node, 'field_media_asset', array('sid' => $sid));
  theirstory_set_field('node', $node, 'field_transcription', array(
    'value' => theirstory_transcript_text($story),
    'format' => theirstory_html_format(),
  ));
  theirstory_set_field('node', $node, 'field_people', $story['participants']);
  theirstory_set_field('node', $node, 'field_tags', theirstory_keywords($story));
  theirstory_set_field('node', $node, 'field_identifier', $story['id']);
  if (!empty($story['project']['name'])) {
    theirstory_set_field('node', $node, 'field_publisher', $story['project']['name']);
  }
  theirstory_set_field('node', $node, 'field_source', 'TheirStory' . (!empty($story['project']['name']) ? ': ' . $story['project']['name'] : ''));
  theirstory_set_field('node', $node, 'field_format', $story['media'] && $story['media']['type'] === 'audio' ? 'Audio' : 'Video');
  theirstory_set_field('node', $node, 'field_dh_type', 'Oral history');
  theirstory_set_field('node', $node, 'field_external_links', array(
    'url' => $story['url'],
    'title' => t('View in TheirStory'),
  ));
  if (!empty($story['record_date'])) {
    theirstory_set_date($node, $story['record_date']);
  }
  if ($settings['category']) {
    theirstory_set_field('node', $node, 'field_category', array('tid' => $settings['category']));
  }
  if ($settings['community']) {
    theirstory_set_field('node', $node, 'field_community_ref', array('nid' => $settings['community']));
  }
  if (!empty($settings['collection'])) {
    theirstory_set_field('node', $node, 'field_collection', array('target_id' => $settings['collection']));
  }
  theirstory_set_protocols('node', $node, $settings);

  node_save($node);
  if (!empty($settings['collection'])) {
    theirstory_add_to_collection((int) $settings['collection'], (int) $node->nid);
  }
  return (int) $node->nid;
}

/**
 * Lists an item in a collection (both sides of the reference).
 */
function theirstory_add_to_collection($collection_nid, $nid) {
  $collection = node_load($collection_nid, NULL, TRUE);
  if (!$collection || $collection->type !== 'collection' || !field_info_instance('node', 'field_digital_heritage_items', 'collection')) {
    return;
  }
  $items = isset($collection->field_digital_heritage_items[LANGUAGE_NONE]) ? $collection->field_digital_heritage_items[LANGUAGE_NONE] : array();
  foreach ($items as $item) {
    if ((int) $item['target_id'] === $nid) {
      return;
    }
  }
  $collection->field_digital_heritage_items[LANGUAGE_NONE][] = array('target_id' => $nid);
  node_save($collection);
}

/**
 * Sets the cultural protocol fields on a node or atom.
 */
function theirstory_set_protocols($entity_type, $entity, array $settings) {
  if (empty($settings['protocols'])) {
    return;
  }
  $bundle = $entity->type;
  // Nodes keep protocols in og_group_ref; Mukurtu media atoms in
  // field_scald_protocol (Mukurtu mirrors it into og_group_ref).
  $field_name = $entity_type === 'scald_atom' ? 'field_scald_protocol' : 'og_group_ref';
  if (field_info_instance($entity_type, $field_name, $bundle)) {
    $entity->{$field_name}[LANGUAGE_NONE] = array();
    foreach ($settings['protocols'] as $pnid) {
      $entity->{$field_name}[LANGUAGE_NONE][] = array('target_id' => $pnid);
    }
  }
  if (field_info_instance($entity_type, 'field_item_privacy_setting', $bundle)) {
    $entity->field_item_privacy_setting[LANGUAGE_NONE] = array(array('value' => $settings['privacy']));
  }
}

/**
 * Sets a field from plain values, adapting to the field's type.
 *
 * Silently skips fields that do not exist on the bundle, so the importer
 * keeps working across Mukurtu configurations. Strings given to taxonomy
 * fields become terms (created on demand) in the field's vocabulary.
 */
function theirstory_set_field($entity_type, $entity, $field_name, $values) {
  $bundle = $entity->type;
  $instance = field_info_instance($entity_type, $field_name, $bundle);
  if (!$instance) {
    return;
  }
  $field = field_info_field($field_name);
  $lang = field_is_translatable($entity_type, $field) ? field_language($entity_type, $entity, $field_name) : LANGUAGE_NONE;
  if (!$lang) {
    $lang = LANGUAGE_NONE;
  }
  // A single item (scalar or associative array) becomes a list of one.
  if (!is_array($values) || !array_key_exists(0, $values)) {
    $values = array($values);
  }
  $items = array();
  foreach ($values as $value) {
    if ($value === NULL || $value === '' || $value === array()) {
      continue;
    }
    switch ($field['type']) {
      case 'taxonomy_term_reference':
        if (is_array($value)) {
          $items[] = $value;
        }
        elseif ($tid = theirstory_term($field, $value)) {
          $items[] = array('tid' => $tid);
        }
        break;

      case 'text':
      case 'text_long':
      case 'text_with_summary':
        $item = is_array($value) ? $value : array('value' => $value);
        if ($field['type'] === 'text') {
          $max = isset($field['settings']['max_length']) ? (int) $field['settings']['max_length'] : 255;
          $item['value'] = truncate_utf8($item['value'], $max, TRUE, TRUE);
          unset($item['format']);
        }
        elseif (!isset($item['format'])) {
          $item['format'] = theirstory_html_format();
        }
        $items[] = $item;
        break;

      case 'list_text':
        $allowed = list_allowed_values($field);
        $match = is_array($value) ? $value['value'] : $value;
        foreach ($allowed as $key => $label) {
          if (strcasecmp($key, $match) === 0 || strcasecmp($label, $match) === 0) {
            $items[] = array('value' => $key);
            break;
          }
        }
        break;

      case 'link_field':
        $items[] = is_array($value) ? $value : array('url' => $value);
        break;

      case 'atom_reference':
        $items[] = is_array($value) ? $value : array('sid' => $value);
        break;

      case 'node_reference':
        $items[] = is_array($value) ? $value : array('nid' => $value);
        break;

      case 'entityreference':
        $items[] = is_array($value) ? $value : array('target_id' => $value);
        break;

      default:
        $items[] = is_array($value) ? $value : array('value' => $value);
    }
  }
  if ($field['cardinality'] != FIELD_CARDINALITY_UNLIMITED) {
    $items = array_slice($items, 0, $field['cardinality']);
  }
  $entity->{$field_name}[$lang] = $items;
}

/**
 * Finds or creates a term by name in the vocabulary a field allows.
 */
function theirstory_term($field, $name) {
  $name = trim($name);
  if ($name === '' || empty($field['settings']['allowed_values'][0]['vocabulary'])) {
    return 0;
  }
  $vocab = taxonomy_vocabulary_machine_name_load($field['settings']['allowed_values'][0]['vocabulary']);
  if (!$vocab) {
    return 0;
  }
  $tid = db_query_range('SELECT tid FROM {taxonomy_term_data} WHERE vid = :vid AND LOWER(name) = LOWER(:name)', 0, 1, array(
    ':vid' => $vocab->vid, ':name' => $name,
  ))->fetchField();
  if ($tid) {
    return (int) $tid;
  }
  $term = (object) array('vid' => $vocab->vid, 'name' => drupal_substr($name, 0, 255));
  taxonomy_term_save($term);
  return (int) $term->tid;
}

/**
 * Sets the creation date, whatever date field type this site uses.
 */
function theirstory_set_date($node, $iso) {
  $ts = strtotime($iso);
  if (!$ts) {
    return;
  }
  $instance = field_info_instance('node', 'field_original_date', $node->type);
  if ($instance) {
    $field = field_info_field('field_original_date');
    if ($field['type'] === 'partial_date_range' || $field['type'] === 'partial_date') {
      $parts = array(
        'year' => (int) date('Y', $ts), 'month' => (int) date('n', $ts), 'day' => (int) date('j', $ts),
      );
      $item = array('from' => $parts, 'txt_short' => '', 'txt_long' => '');
      if ($field['type'] === 'partial_date_range') {
        $item['to'] = $parts;
      }
      $node->field_original_date[LANGUAGE_NONE] = array($item);
    }
  }
  theirstory_set_field('node', $node, 'field_date', date('F j, Y', $ts));
}

/**
 * Index keywords plus story tags, de-duplicated and capped.
 */
function theirstory_keywords(array $story) {
  $out = array();
  foreach ($story['tags'] as $t) {
    $out[drupal_strtolower($t)] = $t;
  }
  foreach ($story['index'] as $seg) {
    foreach ($seg['keywords'] as $k) {
      $out += array(drupal_strtolower($k) => $k);
    }
  }
  return array_slice(array_values($out), 0, 60);
}

/**
 * A summary when TheirStory has no description: the first index synopsis.
 */
function theirstory_auto_summary(array $story) {
  foreach ($story['index'] as $seg) {
    if ($seg['synopsis'] !== '') {
      return $seg['synopsis'];
    }
  }
  return implode(', ', $story['participants']);
}

/**
 * The richest HTML text format available to the importer.
 */
function theirstory_html_format() {
  foreach (array('full_html', 'filtered_html', 'plain_text') as $format) {
    if (filter_format_load($format)) {
      return $format;
    }
  }
  return filter_default_format();
}

/**
 * Description field: the story description and a link back to TheirStory.
 */
function theirstory_build_body(array $story) {
  $html = '';
  if ($story['description'] !== '') {
    $html .= '<p>' . check_plain($story['description']) . '</p>';
  }
  // The index has its own tab on the item page (theirstory-tabs.tpl.php).
  $html .= '<p class="theirstory-source">' . t('Synced from <a href="@url">TheirStory</a>.', array('@url' => $story['url'])) . '</p>';
  return $html;
}

/**
 * Transcript as HTML paragraphs: "[00:01:23] Speaker: text".
 */
function theirstory_transcript_text(array $story) {
  $paragraphs = theirstory_transcript_paragraphs($story);
  $html = '';
  foreach ($paragraphs as $p) {
    $html .= '<p><span class="theirstory-time" data-start="' . $p['start'] . '">[' . theirstory_timecode($p['start']) . ']</span> ';
    if ($p['speaker'] !== '') {
      $html .= '<strong>' . check_plain($p['speaker']) . ':</strong> ';
    }
    $html .= check_plain($p['text']) . '</p>';
  }
  return $html;
}

/**
 * Groups transcript words into their speaker paragraphs.
 */
function theirstory_transcript_paragraphs(array $story) {
  $words = $story['transcript']['words'];
  $paras = $story['transcript']['paragraphs'];
  if (!$words) {
    return array();
  }
  if (!$paras) {
    $paras = array(array('start' => $words[0]['start'], 'end' => end($words)['end'], 'speaker' => ''));
  }
  $out = array();
  $wi = 0;
  $nw = count($words);
  foreach ($paras as $i => $p) {
    $end = isset($paras[$i + 1]) ? $paras[$i + 1]['start'] : INF;
    $text = array();
    while ($wi < $nw && $words[$wi]['start'] < $end) {
      $text[] = $words[$wi]['text'];
      $wi++;
    }
    if ($text) {
      $out[] = array('start' => (float) $p['start'], 'speaker' => $p['speaker'], 'text' => implode(' ', $text));
    }
  }
  return $out;
}

/**
 * Seconds to HH:MM:SS.
 */
function theirstory_timecode($seconds) {
  $s = (int) floor($seconds);
  return sprintf('%02d:%02d:%02d', floor($s / 3600), floor($s / 60) % 60, $s % 60);
}

/**
 * Builds WebVTT captions from the transcript words (cues of ~7s / 12 words).
 */
function theirstory_build_vtt(array $story) {
  $out = "WEBVTT\n\n";
  $words = $story['transcript']['words'];
  $paras = $story['transcript']['paragraphs'];
  $pi = 0;
  $cue = array();
  $n = 1;
  $flush = function () use (&$cue, &$out, &$n) {
    if (!$cue['words']) {
      return;
    }
    $fmt = function ($t) {
      $ms = (int) round($t * 1000);
      return sprintf('%02d:%02d:%02d.%03d', floor($ms / 3600000), floor($ms / 60000) % 60, floor($ms / 1000) % 60, $ms % 1000);
    };
    $speaker = $cue['speaker'] !== '' ? '<v ' . str_replace(array('<', '>'), '', $cue['speaker']) . '>' : '';
    $out .= $n++ . "\n" . $fmt($cue['start']) . ' --> ' . $fmt($cue['end']) . "\n" . $speaker . implode(' ', $cue['words']) . "\n\n";
  };
  $cue = array('words' => array(), 'start' => 0, 'end' => 0, 'speaker' => '');
  foreach ($words as $w) {
    $speaker = '';
    while (isset($paras[$pi + 1]) && $paras[$pi + 1]['start'] <= $w['start']) {
      $pi++;
    }
    if (isset($paras[$pi])) {
      $speaker = $paras[$pi]['speaker'];
    }
    if ($cue['words'] && ($speaker !== $cue['speaker'] || count($cue['words']) >= 12 || $w['end'] - $cue['start'] > 7)) {
      $flush();
      $cue = array('words' => array(), 'start' => 0, 'end' => 0, 'speaker' => '');
    }
    if (!$cue['words']) {
      $cue['start'] = $w['start'];
      $cue['speaker'] = $speaker;
    }
    $cue['words'][] = $w['text'];
    $cue['end'] = max($w['end'], $cue['start'] + 0.2);
  }
  $flush();
  return $out;
}
