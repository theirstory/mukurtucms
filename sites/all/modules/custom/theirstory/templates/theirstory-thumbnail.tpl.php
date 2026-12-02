<?php
/**
 * @file
 * Poster for listings: the story thumbnail with a play/listen badge.
 *
 * Variables: $atom, $media, $thumbnail (URL, may be empty).
 */
$is_audio = !empty($media['type']) && $media['type'] === 'audio';
?>
<div class="theirstory-thumb<?php print $is_audio ? ' theirstory-thumb--audio' : ''; ?>">
  <?php if ($thumbnail): ?>
    <img src="<?php print check_url($thumbnail); ?>" alt="<?php print check_plain($atom->title); ?>" loading="lazy">
  <?php endif; ?>
  <span class="theirstory-thumb__badge" aria-hidden="true"><?php print $is_audio ? '&#9835;' : '&#9654;'; ?></span>
  <?php if (!empty($atom->data['duration'])): ?>
    <span class="theirstory-thumb__time"><?php print theirstory_timecode($atom->data['duration']); ?></span>
  <?php endif; ?>
</div>
