<?php
/**
 * @file
 * Puts synced interviews in the FOSSDA collection and features a few on the
 * home page. Run after importing: drush scr .docker/seed/feature.php
 */
$collection = (int) variable_get('theirstory_collection', 0);
$featured = array(
  '6478993091128830ca4337fa', // Eric Allman
  '6474e77cea3e446a1dd6e2b4', // Tony Wasserman
  '64bffb3193d4b8f9b67c4a28', // Cat Allman
  '670985488399caa913d2cfc9', // Bart Decrem
  '64409cb2c90f756835023bdf', // Deb Goodkin
  '614f8df9bcafbe0005bb18e9', // Introduction to FOSSDA
);
foreach (db_query('SELECT story_id, nid FROM {theirstory_item}') as $row) {
  if ($collection) {
    theirstory_add_to_collection($collection, (int) $row->nid);
  }
  $promote = in_array($row->story_id, $featured, TRUE) ? 1 : 0;
  db_update('node')->fields(array('promote' => $promote))->condition('nid', $row->nid)->execute();
  db_update('node_revision')->fields(array('promote' => $promote))->condition('nid', $row->nid)->execute();
}
cache_clear_all();
drush_print('Featured ' . count($featured) . '; collection ' . $collection);
