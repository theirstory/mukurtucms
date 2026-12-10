<?php
/**
 * @file
 * Drush commands for TheirStory imports.
 */

/**
 * Implements hook_drush_command().
 */
function theirstory_drush_command() {
  $items['theirstory-import'] = array(
    'description' => 'Import TheirStory stories (by id, or every story in a folder).',
    'arguments' => array('ids' => 'Story ids, space separated.'),
    'options' => array(
      'folder' => 'Import every story in this TheirStory folder id.',
      'project' => 'Import every story at the root of this TheirStory project id.',
      'protocols' => 'Comma-separated cultural protocol nids (defaults to the settings).',
    ),
    'aliases' => array('tsi'),
  );
  $items['theirstory-copy-media'] = array(
    'description' => 'Download queued media copies now (cron does this otherwise).',
    'aliases' => array('tscm'),
  );
  $items['theirstory-status'] = array(
    'description' => 'List synced TheirStory stories.',
    'aliases' => array('tss'),
  );
  return $items;
}

/**
 * Command callback: theirstory-import.
 */
function drush_theirstory_import() {
  $ids = func_get_args();
  if ($folder = drush_get_option('folder')) {
    $data = theirstory_api_request('folders/' . rawurlencode($folder) . '/findall?pageSize=500');
    $ids = array_merge($ids, $data['story_ids']);
  }
  if ($project = drush_get_option('project')) {
    foreach (theirstory_api_list_stories($project) as $s) {
      $ids[] = $s['_id'];
    }
  }
  if (!$ids) {
    return drush_set_error('THEIRSTORY', dt('Give story ids, --folder or --project.'));
  }
  $overrides = array();
  if ($p = drush_get_option('protocols')) {
    $overrides['protocols'] = array_map('intval', explode(',', $p));
  }
  $counts = array();
  foreach (array_unique($ids) as $id) {
    try {
      $package = theirstory_api_fetch_package($id);
      $r = theirstory_import_package($package, 'pull', $overrides);
      $counts[$r['status']] = (isset($counts[$r['status']]) ? $counts[$r['status']] : 0) + 1;
      drush_log(dt('@status node/@nid  @title', array('@status' => str_pad($r['status'], 9), '@nid' => $r['nid'], '@title' => $package['story']['title'])), 'ok');
    }
    catch (Exception $e) {
      $counts['failed'] = (isset($counts['failed']) ? $counts['failed'] : 0) + 1;
      drush_log(dt('failed    @id: @msg', array('@id' => $id, '@msg' => $e->getMessage())), 'error');
    }
  }
  drush_print(json_encode($counts));
}

/**
 * Command callback: theirstory-status.
 */
function drush_theirstory_status() {
  $rows = array(array('story_id', 'nid', 'sid', 'source', 'synced', 'title'));
  $result = db_query('SELECT t.*, n.title FROM {theirstory_item} t LEFT JOIN {node} n ON n.nid = t.nid ORDER BY t.synced DESC');
  foreach ($result as $r) {
    $rows[] = array($r->story_id, $r->nid, $r->sid, $r->source, format_date($r->synced, 'short'), $r->title);
  }
  drush_print_table($rows, TRUE);
}

/**
 * Command callback: theirstory-copy-media.
 */
function drush_theirstory_copy_media() {
  $queue = DrupalQueue::get(THEIRSTORY_MEDIA_QUEUE);
  $n = 0;
  while ($item = $queue->claimItem(3600)) {
    theirstory_media_copy_worker($item->data);
    $queue->deleteItem($item);
    $n++;
  }
  drush_log(dt('Processed @n queued media copies.', array('@n' => $n)), 'ok');
}
