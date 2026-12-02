<?php
/**
 * @file
 * The TheirStory index (the Index tab): segments with timecode, title,
 * synopsis and keywords. Searchable, and the segment being played is
 * highlighted (behaviour in theirstory.js).
 *
 * Variables: $index (list of start, title, synopsis, keywords).
 */
?>
<div class="ts-index">
  <div class="ts-bar">
    <div class="ts-search" role="search">
      <input type="search" class="ts-query" placeholder="<?php print t('Search index'); ?>" aria-label="<?php print t('Search index'); ?>">
      <span class="ts-count" aria-live="polite"></span>
    </div>
  </div>
  <div class="ts-scroll">
    <ol class="ts-index__list">
      <?php foreach ($index as $seg): ?>
        <li class="ts-index__seg" data-start="<?php print (float) $seg['start']; ?>">
          <h4 class="ts-index__head">
            <span class="theirstory-time" data-start="<?php print (float) $seg['start']; ?>"><?php print theirstory_timecode($seg['start']); ?></span>
            <span class="ts-index__title ts-text"><?php print check_plain($seg['title'] !== '' ? $seg['title'] : t('Untitled section')); ?></span>
          </h4>
          <?php if ($seg['synopsis'] !== ''): ?>
            <p class="ts-index__synopsis ts-text"><?php print check_plain($seg['synopsis']); ?></p>
          <?php endif; ?>
          <?php if (!empty($seg['keywords'])): ?>
            <p class="ts-index__keywords"><span class="ts-index__label"><?php print t('Keywords'); ?>:</span> <span class="ts-text"><?php print check_plain(implode(', ', $seg['keywords'])); ?></span></p>
          <?php endif; ?>
        </li>
      <?php endforeach; ?>
    </ol>
    <p class="ts-index__empty" hidden><?php print t('No sections match.'); ?></p>
  </div>
</div>
