<?php
/**
 * @file
 * TheirStory player: Mux Player streaming the story's public Mux playback ID,
 * with captions built from the TheirStory transcript and chapters from its
 * index (added by theirstory.js).
 *
 * Variables: $atom, $media (type, playback_id, poster_url), $thumbnail (local
 * poster URL), $vtt_url, $chapters (list of {start, title}), $copy_status and
 * $copy_url (the local copy of the media file, when one was asked for). The
 * stream wins when there is one; otherwise the local copy plays in the
 * browser's own player. The tabs under it on the item page come from
 * theirstory-tabs.tpl.php.
 */
$is_audio = !empty($media['type']) && $media['type'] === 'audio';
$poster = !empty($media['poster_url']) ? $media['poster_url'] : $thumbnail;
?>
<div class="theirstory-player<?php print $is_audio ? ' theirstory-player--audio' : ''; ?>" data-story-id="<?php print check_plain($atom->base_id); ?>">
  <?php if (empty($media['playback_id']) && $copy_url): ?>
    <?php if ($is_audio && $thumbnail): ?>
      <img class="theirstory-player__poster" src="<?php print check_url($thumbnail); ?>" alt="">
    <?php endif; ?>
    <<?php print $is_audio ? 'audio' : 'video'; ?> class="theirstory-player__native" controls preload="metadata"
      src="<?php print check_url($copy_url); ?>"
      <?php if (!$is_audio && $thumbnail): ?>poster="<?php print check_url($thumbnail); ?>"<?php endif; ?>
      data-chapters="<?php print check_plain(drupal_json_encode($chapters)); ?>">
      <track kind="captions" srclang="en" label="<?php print t('Transcript'); ?>" src="<?php print check_url($vtt_url); ?>" default>
    </<?php print $is_audio ? 'audio' : 'video'; ?>>
    <?php if ($is_audio): ?>
      <p class="theirstory-player__note"><?php print t('Audio recording'); ?></p>
    <?php endif; ?>
  <?php elseif (empty($media['playback_id'])): ?>
    <p class="theirstory-no-media">
      <?php print in_array($copy_status, array('queued', 'copying'), TRUE)
        ? t('The media is being copied to this site and will play here soon.')
        : t('Media for this story is not yet available from TheirStory.'); ?>
    </p>
  <?php else: ?>
    <?php if ($is_audio && $thumbnail): ?>
      <img class="theirstory-player__poster" src="<?php print check_url($thumbnail); ?>" alt="">
    <?php endif; ?>
    <mux-player
      playback-id="<?php print check_plain($media['playback_id']); ?>"
      stream-type="on-demand"
      <?php if ($is_audio): ?>audio<?php elseif ($poster): ?>poster="<?php print check_url($poster); ?>"<?php endif; ?>
      metadata-video-title="<?php print check_plain($atom->title); ?>"
      metadata-video-id="<?php print check_plain($atom->base_id); ?>"
      accent-color="#1f6f5c"
      crossorigin="anonymous"
      data-chapters="<?php print check_plain(drupal_json_encode($chapters)); ?>">
      <track kind="captions" srclang="en" label="<?php print t('Transcript'); ?>" src="<?php print check_url($vtt_url); ?>" default>
    </mux-player>
    <?php if ($is_audio): ?>
      <p class="theirstory-player__note"><?php print t('Audio recording'); ?></p>
    <?php endif; ?>
  <?php endif; ?>
</div>
