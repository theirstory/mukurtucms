<?php
/**
 * @file
 * Interactive transcript (the Transcript tab): follows playback word by word,
 * seeks on click, and can be searched (behaviour in theirstory.js).
 *
 * Index chapters are listed down the left; the one being read is highlighted.
 *
 * Variables: $paragraphs (list of start, speaker, chapter, words).
 */
$chapters = array();
foreach ($paragraphs as $p) {
  if ($p['chapter']) {
    $chapters[] = $p['chapter'];
  }
}
?>
<div class="ts-transcript">
  <div class="ts-bar">
    <div class="ts-search" role="search">
      <input type="search" class="ts-query" placeholder="<?php print t('Search transcript'); ?>" aria-label="<?php print t('Search transcript'); ?>">
      <span class="ts-count" aria-live="polite"></span>
      <button type="button" class="ts-btn ts-prev" aria-label="<?php print t('Previous match'); ?>" disabled>&#8593;</button>
      <button type="button" class="ts-btn ts-next" aria-label="<?php print t('Next match'); ?>" disabled>&#8595;</button>
    </div>
    <button type="button" class="ts-btn ts-follow" aria-pressed="true"><?php print t('Follow along'); ?></button>
  </div>
  <div class="ts-transcript__layout<?php print $chapters ? ' has-chapters' : ''; ?>">
  <?php if ($chapters): ?>
    <nav class="ts-chapters" aria-label="<?php print t('Chapters'); ?>">
      <ol class="ts-chapters__list">
        <?php foreach ($chapters as $i => $c): ?>
          <li><button type="button" class="ts-chapters__item" data-chapter="<?php print $i; ?>" data-start="<?php print $c['start']; ?>"><span class="ts-chapters__time"><?php print theirstory_timecode($c['start']); ?></span> <span class="ts-chapters__title"><?php print check_plain($c['title']); ?></span></button></li>
        <?php endforeach; ?>
      </ol>
    </nav>
  <?php endif; ?>
  <div class="ts-scroll ts-transcript__body" tabindex="0" aria-label="<?php print t('Transcript text'); ?>">
    <?php $last_speaker = NULL; $ci = 0; ?>
    <?php foreach ($paragraphs as $p): ?>
      <?php if ($p['chapter']): ?>
        <h4 class="ts-transcript__chapter" data-chapter="<?php print $ci++; ?>"><?php print check_plain($p['chapter']['title']); ?></h4>
      <?php endif; ?>
      <p class="ts-transcript__p">
        <span class="theirstory-time" data-start="<?php print $p['start']; ?>"><?php print theirstory_timecode($p['start']); ?></span>
        <?php if ($p['speaker'] !== '' && ($p['speaker'] !== $last_speaker || $p['chapter'])): ?>
          <strong class="ts-transcript__speaker"><?php print check_plain($p['speaker']); ?></strong>
        <?php endif; ?>
        <?php $last_speaker = $p['speaker']; ?>
        <?php foreach ($p['words'] as $w): ?><span data-s="<?php print $w[0]; ?>"><?php print check_plain($w[1]); ?></span> <?php endforeach; ?>
      </p>
    <?php endforeach; ?>
  </div>
  </div>
</div>
