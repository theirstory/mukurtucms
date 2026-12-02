<?php
/**
 * @file
 * Creates the FOSSDA community, an open cultural protocol and an
 * "Oral Histories" category, then points the TheirStory module at them.
 *
 * Run: drush scr .docker/seed/setup.php
 * Idempotent: re-running reuses what already exists.
 */

function seed_node($type, $title, array $fields) {
  $nid = db_query('SELECT nid FROM {node} WHERE type = :t AND title = :title', array(':t' => $type, ':title' => $title))->fetchField();
  if ($nid) {
    return (int) $nid;
  }
  $node = new stdClass();
  $node->type = $type;
  node_object_prepare($node);
  $node->title = $title;
  $node->language = LANGUAGE_NONE;
  $node->uid = 1;
  $node->status = 1;
  foreach ($fields as $name => $items) {
    $node->{$name}[LANGUAGE_NONE] = $items;
  }
  node_save($node);
  return (int) $node->nid;
}

$community = seed_node('community', 'FOSSDA', array(
  'body' => array(array('value' => 'The Free and Open Source Stories Digital Archive: oral histories from the people who built free and open source software. Synced from TheirStory.', 'format' => 'filtered_html')),
  'group_group' => array(array('value' => 1)),
  'group_access' => array(array('value' => 0)),
  'group_register' => array(array('value' => 0)),
  'og_roles_permissions' => array(array('value' => 0)),
  'field_membership_list_options' => array(array('value' => 'none')),
));

$protocol = seed_node('cultural_protocol_group', 'FOSSDA Public', array(
  'body' => array(array('value' => 'Open to everyone.', 'format' => 'filtered_html')),
  'og_group_ref' => array(array('target_id' => $community)),
  'group_group' => array(array('value' => 1)),
  'group_access' => array(array('value' => 0)),
  'group_register' => array(array('value' => 0)),
  'og_roles_permissions' => array(array('value' => 0)),
  'field_protocl_signup_permissions' => array(array('value' => 'open')),
  'field_membership_list_options' => array(array('value' => 'none')),
));

$vocab = taxonomy_vocabulary_machine_name_load('category');
$tid = db_query('SELECT tid FROM {taxonomy_term_data} WHERE vid = :v AND name = :n', array(':v' => $vocab->vid, ':n' => 'Oral Histories'))->fetchField();
if (!$tid) {
  $term = (object) array('vid' => $vocab->vid, 'name' => 'Oral Histories');
  taxonomy_term_save($term);
  $tid = $term->tid;
}

/**
 * Saves an image file as a Scald image atom (reused by title).
 */
function seed_image_atom($path, $title, array $protocols) {
  if (!file_exists($path)) {
    drush_log("Skipping missing seed image $path", 'warning');
    return 0;
  }
  $sid = db_query("SELECT sid FROM {scald_atoms} WHERE type = 'image' AND title = :t", array(':t' => $title))->fetchField();
  if ($sid) {
    return (int) $sid;
  }
  $file = file_save_data(file_get_contents($path), 'public://' . basename($path), FILE_EXISTS_REPLACE);
  $atom = new ScaldAtom('image', 'scald_image');
  $atom->title = $title;
  $atom->base_id = $file->fid;
  $atom->scald_thumbnail[LANGUAGE_NONE][0] = (array) $file;
  if ($protocols) {
    $atom->field_scald_protocol[LANGUAGE_NONE] = array_map(function ($nid) {
      return array('target_id' => $nid);
    }, $protocols);
  }
  $atom->field_item_privacy_setting[LANGUAGE_NONE][0]['value'] = 'any';
  return (int) scald_atom_save($atom);
}

$images = dirname(__FILE__) . '/images';
$logo_sid = seed_image_atom("$images/fossda-logo-square.jpg", 'FOSSDA logo', array());
$wide_logo_sid = seed_image_atom("$images/fossda-logo.jpg", 'FOSSDA logo (wide)', array());
$hero_sid = seed_image_atom("$images/hero.jpg", 'FOSSDA hero: Elisabetta Mori and Eric Allman', array());

// Community image: "Browse by Community" only lists communities that have one.
if ($logo_sid) {
  $c = node_load($community, NULL, TRUE);
  $c->field_community_image[LANGUAGE_NONE] = array(array('sid' => $logo_sid));
  $c->field_community_image_thumbnail[LANGUAGE_NONE] = array(array('sid' => $logo_sid));
  node_save($c);
}

$collection = seed_node('collection', 'FOSSDA Oral Histories', array(
  'field_collection_summary' => array(array('value' => 'Interviews with the people who built free and open source software.')),
  'field_description' => array(array('value' => '<p>The Free and Open Source Stories Digital Archive (FOSSDA) records the people behind free and open source software in their own words. These interviews were recorded and indexed in TheirStory and synced to Mukurtu.</p>', 'format' => 'filtered_html')),
  'field_collection_image' => $wide_logo_sid ? array(array('sid' => $wide_logo_sid)) : array(),
  'field_collection_credit' => array(array('value' => 'FOSSDA / TheirStory')),
  'field_community_ref' => array(array('nid' => $community)),
  'og_group_ref' => array(array('target_id' => $protocol)),
  'field_item_privacy_setting' => array(array('value' => 'any')),
));

// Home page hero.
foreach (array('frontpage-hero-image-one-column', 'frontpage-hero-image-two-columns') as $delta) {
  if ($bean = bean_load_delta($delta)) {
    if ($hero_sid) {
      $bean->field_hero_image[LANGUAGE_NONE] = array(array('sid' => $hero_sid));
    }
    if (isset($bean->field_hero_image_caption)) {
      $bean->field_hero_image_caption[LANGUAGE_NONE] = array(array('value' => 'Free and Open Source Stories Digital Archive'));
    }
    if (isset($bean->field_welcome_title)) {
      $bean->field_welcome_title[LANGUAGE_NONE] = array(array('value' => 'Free and Open Source Stories Digital Archive'));
      $bean->field_welcome_message[LANGUAGE_NONE] = array(array('value' => 'Oral histories from the people who built free and open source software, synced from TheirStory.', 'format' => 'filtered_html'));
    }
    $bean->save();
  }
}
variable_set('site_slogan', 'Free and Open Source Stories Digital Archive');

// This site shows what syncs from TheirStory, which has no dictionary words:
// hide the Dictionary links rather than show an empty page.
foreach (db_query("SELECT mlid FROM {menu_links} WHERE menu_name IN ('menu-browse-menu', 'main-menu') AND link_path IN ('dictionary', 'node/add/dictionary-word') AND hidden = 0")->fetchCol() as $mlid) {
  $link = menu_link_load($mlid);
  $link['hidden'] = 1;
  menu_link_save($link);
}

variable_set('theirstory_api_url', 'https://node.theirstory.io');
variable_set('theirstory_collection', $collection);
variable_set('theirstory_protocols', array($protocol));
variable_set('theirstory_privacy', 'any');
variable_set('theirstory_category', (int) $tid);
variable_set('theirstory_community', $community);
variable_set('theirstory_uid', 1);
if (!variable_get('theirstory_push_key', '')) {
  variable_set('theirstory_push_key', 'tsmk_' . drupal_random_key(32));
}
drush_print(json_encode(array('community' => $community, 'protocol' => $protocol, 'category' => (int) $tid, 'collection' => $collection)));
