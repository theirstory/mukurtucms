<?php
/**
 * @file
 * Tabs under the player on a synced item's page: Metadata (the Summary and
 * Description fields), Index and Transcript. Behaviour in theirstory.js; a
 * link to #transcript or #index opens that tab.
 *
 * Variables: $metadata (field render arrays), $paragraphs (transcript, see
 * theirstory_transcript_words()), $index (segments), $story_id.
 */
$id = 'ts-tabs-' . drupal_html_class($story_id);
$tabs = array();
if ($metadata) {
  $tabs['metadata'] = t('Metadata');
}
if ($index) {
  $tabs['index'] = t('Index');
}
if ($paragraphs) {
  $tabs['transcript'] = t('Transcript');
}
$first = key($tabs);
?>
<?php if ($tabs): ?>
<div class="ts-tabs" id="<?php print $id; ?>">
  <div class="ts-tabs__list" role="tablist" aria-label="<?php print t('About this story'); ?>">
    <?php foreach ($tabs as $key => $label): ?>
      <button type="button" role="tab" class="ts-tabs__tab" id="<?php print "$id-$key-tab"; ?>" data-tab="<?php print $key; ?>" aria-controls="<?php print "$id-$key"; ?>" aria-selected="<?php print $key === $first ? 'true' : 'false'; ?>" tabindex="<?php print $key === $first ? '0' : '-1'; ?>"><?php print $label; ?></button>
    <?php endforeach; ?>
  </div>
  <?php foreach ($tabs as $key => $label): ?>
    <div class="ts-tabs__panel ts-tabs__panel--<?php print $key; ?>" role="tabpanel" id="<?php print "$id-$key"; ?>" data-tab="<?php print $key; ?>" aria-labelledby="<?php print "$id-$key-tab"; ?>"<?php print $key === $first ? '' : ' hidden'; ?>>
      <?php
      if ($key === 'metadata') {
        print render($metadata);
      }
      elseif ($key === 'transcript') {
        print theme('theirstory_transcript', array('paragraphs' => $paragraphs));
      }
      else {
        print theme('theirstory_index', array('index' => $index));
      }
      ?>
    </div>
  <?php endforeach; ?>
</div>
<?php endif; ?>
