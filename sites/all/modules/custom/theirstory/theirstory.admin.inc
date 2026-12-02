<?php
/**
 * @file
 * Settings form and the "Import from TheirStory" page.
 */

/**
 * Settings: API connection, push key and where items land.
 */
function theirstory_settings_form($form, &$form_state) {
  $form['pull'] = array(
    '#type' => 'fieldset',
    '#title' => t('Pull from TheirStory'),
    '#description' => t('Lets editors browse TheirStory and import stories from <a href="@url">Import from TheirStory</a>.', array('@url' => url('admin/content/theirstory'))),
  );
  $form['pull']['theirstory_api_url'] = array(
    '#type' => 'textfield',
    '#title' => t('TheirStory API URL'),
    '#default_value' => variable_get('theirstory_api_url', 'https://node.theirstory.io'),
    '#required' => TRUE,
  );
  $has_token = variable_get('theirstory_api_token', '') !== '';
  $form['pull']['theirstory_api_token'] = array(
    '#type' => 'password',
    '#title' => t('TheirStory API token'),
    '#description' => $has_token ? t('A token is saved. Leave blank to keep it.') : t('Paste an API token from TheirStory.'),
  );

  $form['push'] = array(
    '#type' => 'fieldset',
    '#title' => t('Sync from TheirStory'),
    '#description' => t('In TheirStory, choose <em>Sync to Mukurtu</em> and enter this site URL (@site) and the sync key below.', array('@site' => $GLOBALS['base_url'])),
  );
  $key = variable_get('theirstory_push_key', '');
  $form['push']['key'] = array(
    '#type' => 'item',
    '#title' => t('Sync key'),
    '#markup' => $key ? '<code>' . check_plain($key) . '</code>' : t('None yet.'),
  );
  $form['push']['regenerate'] = array(
    '#type' => 'submit',
    '#value' => $key ? t('Regenerate sync key') : t('Generate sync key'),
    '#submit' => array('theirstory_settings_regenerate_key'),
    '#limit_validation_errors' => array(),
  );

  $form['target'] = array(
    '#type' => 'fieldset',
    '#title' => t('Where imported stories go'),
  );
  $form['target'] += theirstory_target_elements(theirstory_default_target(), 'theirstory_');
  $form['target']['theirstory_uid'] = array(
    '#type' => 'textfield',
    '#title' => t('Author user ID'),
    '#default_value' => variable_get('theirstory_uid', 1),
    '#size' => 6,
  );

  $form['#submit'][] = 'theirstory_settings_form_submit';
  return system_settings_form($form);
}

/**
 * Keeps the saved token when the field is left blank.
 */
function theirstory_settings_form_submit($form, &$form_state) {
  if ($form_state['values']['theirstory_api_token'] === '') {
    $form_state['values']['theirstory_api_token'] = variable_get('theirstory_api_token', '');
  }
  $form_state['values']['theirstory_protocols'] = array_values(array_filter($form_state['values']['theirstory_protocols']));
}

/**
 * Generates a new random push key.
 */
function theirstory_settings_regenerate_key($form, &$form_state) {
  variable_set('theirstory_push_key', 'tsmk_' . drupal_random_key(32));
  drupal_set_message(t('A new sync key was generated. Update it in TheirStory.'));
}

/**
 * Protocol, privacy and category elements, shared by both forms.
 */
function theirstory_target_elements(array $defaults, $prefix) {
  $protocols = theirstory_protocol_options();
  $el[$prefix . 'protocols'] = array(
    '#type' => 'checkboxes',
    '#title' => t('Cultural protocols'),
    '#options' => $protocols,
    '#default_value' => $defaults['protocols'],
    '#description' => $protocols ? '' : t('No cultural protocols exist yet. <a href="@url">Create one</a> first.', array('@url' => url('node/add/cultural-protocol-group'))),
  );
  $el[$prefix . 'privacy'] = array(
    '#type' => 'radios',
    '#title' => t('Protocol sharing'),
    '#options' => array(
      'any' => t('Any: members of any selected protocol can see the item'),
      'all' => t('All: only members of all selected protocols can see the item'),
    ),
    '#default_value' => $defaults['privacy'],
  );
  $el[$prefix . 'category'] = array(
    '#type' => 'select',
    '#title' => t('Category'),
    '#options' => array(0 => t('- None -')) + theirstory_category_options(),
    '#default_value' => $defaults['category'],
  );
  return $el;
}

/**
 * Import page: pick a project and folder, then the stories to import.
 */
function theirstory_import_form($form, &$form_state) {
  if (variable_get('theirstory_api_token', '') === '') {
    drupal_set_message(t('Add a TheirStory API token in <a href="@url">TheirStory settings</a> first.', array('@url' => url('admin/config/services/theirstory'))), 'warning');
    return $form;
  }
  // During an AJAX rebuild the chosen project is only in the raw input.
  $values = (isset($form_state['values']) ? $form_state['values'] : array()) + (isset($form_state['input']) ? $form_state['input'] : array());

  try {
    $projects = array();
    foreach (theirstory_api_projects() as $p) {
      $projects[$p['id'] ?? $p['_id']] = $p['name'];
    }
  }
  catch (Exception $e) {
    drupal_set_message($e->getMessage(), 'error');
    return $form;
  }
  // A pasted project link/ID wins: /projects only lists the token's current
  // TheirStory organization, but any project the user can access works by ID.
  $manual = '';
  if (!empty($values['project_link']) && preg_match('/([a-f0-9]{24})/i', $values['project_link'], $m)) {
    $manual = drupal_strtolower($m[1]);
  }
  elseif (empty($values) && ($last = variable_get('theirstory_last_project', '')) && !isset($projects[$last])) {
    $manual = $last;
  }
  if ($manual) {
    if (!isset($projects[$manual])) {
      try {
        $p = theirstory_api_request('projects/' . $manual);
        $p = isset($p['project']) ? $p['project'] : $p;
        $projects = array($manual => $p['name'] . ' ' . t('(by ID)')) + $projects;
      }
      catch (Exception $e) {
        drupal_set_message(t('Could not open TheirStory project @id: @msg', array('@id' => $manual, '@msg' => $e->getMessage())), 'error');
        $manual = '';
      }
    }
    if ($manual) {
      variable_set('theirstory_last_project', $manual);
    }
  }
  $project = $manual ? $manual : (!empty($values['project']) && isset($projects[$values['project']]) ? $values['project'] : key($projects));

  $form['source'] = array(
    '#type' => 'fieldset',
    '#title' => t('TheirStory source'),
    '#attributes' => array('class' => array('container-inline')),
  );
  $form['source']['project'] = array(
    '#type' => 'select',
    '#title' => t('Project'),
    '#options' => $projects,
    '#default_value' => $project,
    '#ajax' => array(
      'callback' => 'theirstory_import_form_folders_ajax',
      'wrapper' => 'theirstory-folder',
    ),
  );
  $form['source']['project_link'] = array(
    '#type' => 'textfield',
    '#title' => t('or paste a project link'),
    '#size' => 30,
    '#default_value' => $manual,
  );
  $folders = array('' => t('- Project root -'));
  try {
    foreach (theirstory_api_folders($project) as $f) {
      $folders[$f['_id']] = $f['name'];
    }
  }
  catch (Exception $e) {
    drupal_set_message($e->getMessage(), 'warning');
  }
  $folder = isset($values['folder']) && isset($folders[$values['folder']]) ? $values['folder'] : '';
  $form['source']['folder'] = array(
    '#type' => 'select',
    '#title' => t('Folder'),
    '#options' => $folders,
    '#default_value' => $folder,
    '#prefix' => '<span id="theirstory-folder">',
    '#suffix' => '</span>',
  );
  $form['source']['load'] = array(
    '#type' => 'submit',
    '#value' => t('Show stories'),
    '#submit' => array('theirstory_import_form_rebuild'),
  );

  if (empty($form_state['theirstory_loaded'])) {
    return $form;
  }

  try {
    $stories = theirstory_api_list_stories($project, $folder);
  }
  catch (Exception $e) {
    drupal_set_message($e->getMessage(), 'error');
    return $form;
  }
  $imported = db_query('SELECT story_id, nid, synced FROM {theirstory_item}')->fetchAllAssoc('story_id');
  $rows = array();
  foreach ($stories as $s) {
    $names = array();
    foreach ((array) ($s['participants'] ?? array()) as $p) {
      if (!empty($p['name'])) {
        $names[] = $p['name'];
      }
    }
    $status = t('Not imported');
    if (isset($imported[$s['_id']])) {
      $status = l(t('Imported @date', array('@date' => format_date($imported[$s['_id']]->synced, 'short'))), 'node/' . $imported[$s['_id']]->nid);
    }
    $rows[$s['_id']] = array(
      'title' => check_plain($s['title']),
      'participants' => check_plain(implode(', ', $names)),
      'duration' => !empty($s['duration']) ? theirstory_timecode($s['duration']) : '',
      'date' => !empty($s['record_date']) ? format_date(strtotime($s['record_date']), 'custom', 'Y-m-d') : '',
      'status' => $status,
    );
  }
  $form['stories'] = array(
    '#type' => 'tableselect',
    '#header' => array(
      'title' => t('Story'),
      'participants' => t('Participants'),
      'duration' => t('Length'),
      'date' => t('Recorded'),
      'status' => t('In Mukurtu'),
    ),
    '#options' => $rows,
    '#empty' => t('No stories here.'),
  );

  $form['target'] = array(
    '#type' => 'fieldset',
    '#title' => t('Import into'),
    '#collapsible' => TRUE,
  );
  $form['target'] += theirstory_target_elements(theirstory_default_target(), 'target_');

  $form['import'] = array(
    '#type' => 'submit',
    '#value' => t('Import selected'),
    '#submit' => array('theirstory_import_form_submit'),
  );
  return $form;
}

/**
 * AJAX: refresh the folder list when the project changes.
 */
function theirstory_import_form_folders_ajax($form, $form_state) {
  return $form['source']['folder'];
}

/**
 * "Show stories": rebuild the form with the story table.
 */
function theirstory_import_form_rebuild($form, &$form_state) {
  $form_state['theirstory_loaded'] = TRUE;
  $form_state['rebuild'] = TRUE;
}

/**
 * Starts a batch that imports each selected story.
 */
function theirstory_import_form_submit($form, &$form_state) {
  $ids = array_values(array_filter($form_state['values']['stories']));
  if (!$ids) {
    drupal_set_message(t('Select at least one story.'), 'warning');
    $form_state['theirstory_loaded'] = TRUE;
    $form_state['rebuild'] = TRUE;
    return;
  }
  $target = array(
    'protocols' => array_values(array_filter(array_map('intval', $form_state['values']['target_protocols']))),
    'privacy' => $form_state['values']['target_privacy'],
    'category' => (int) $form_state['values']['target_category'],
  );
  $operations = array();
  foreach ($ids as $id) {
    $operations[] = array('theirstory_batch_import', array($id, $target));
  }
  batch_set(array(
    'title' => t('Importing from TheirStory'),
    'operations' => $operations,
    'finished' => 'theirstory_batch_finished',
    'file' => drupal_get_path('module', 'theirstory') . '/theirstory.admin.inc',
  ));
}

/**
 * Batch operation: import one story.
 */
function theirstory_batch_import($story_id, array $target, &$context) {
  try {
    $package = theirstory_api_fetch_package($story_id);
    $result = theirstory_import_package($package, 'pull', $target);
    $context['results'][$result['status']][] = l($package['story']['title'], 'node/' . $result['nid']);
    $context['message'] = check_plain($package['story']['title']);
  }
  catch (Exception $e) {
    $context['results']['failed'][] = check_plain($story_id) . ': ' . check_plain($e->getMessage());
  }
}

/**
 * Batch finished: report what happened.
 */
function theirstory_batch_finished($success, $results, $operations) {
  foreach (array('created' => 'status', 'updated' => 'status', 'unchanged' => 'status', 'failed' => 'error') as $key => $type) {
    if (!empty($results[$key])) {
      drupal_set_message(t('@label: !items', array(
        '@label' => drupal_ucfirst($key),
        '!items' => theme('item_list', array('items' => $results[$key])),
      )), $type);
    }
  }
}
