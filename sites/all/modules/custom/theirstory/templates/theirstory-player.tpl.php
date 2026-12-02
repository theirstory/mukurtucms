<?php
/**
 * @file
 * TheirStory player: the story's public Mux stream with transcript captions.
 *
 * Variables: $atom, $media (type, mp4_url, hls_url, poster_url),
 * $thumbnail (local poster URL), $vtt_url.
 *
 * The "mediaelement-processed" class keeps Mukurtu's MediaElement.js from
 * re-skinning the element, so captions and sizing stay native.
 */
$is_audio = !empty($media['type']) && $media['type'] === 'audio';
$poster = !empty($media['poster_url']) ? $media['poster_url'] : $thumbnail;
?>
<div class="theirstory-player<?php print $is_audio ? ' theirstory-player--audio' : ''; ?>" data-story-id="<?php print check_plain($atom->base_id); ?>">
  <?php if (empty($media['mp4_url'])): ?>
    <p class="theirstory-no-media"><?php print t('Media for this story is not yet available from TheirStory.'); ?></p>
  <?php elseif ($is_audio): ?>
    <?php if ($thumbnail): ?>
      <img class="theirstory-player__poster" src="<?php print check_url($thumbnail); ?>" alt="">
    <?php endif; ?>
    <audio class="theirstory-native mediaelement-processed" controls preload="metadata" crossorigin="anonymous">
      <source src="<?php print check_url($media['mp4_url']); ?>" type="audio/mp4">
      <track kind="captions" srclang="en" label="<?php print t('Transcript'); ?>" src="<?php print check_url($vtt_url); ?>" default>
    </audio>
    <p class="theirstory-player__note"><?php print t('Audio recording'); ?></p>
  <?php else: ?>
    <video class="theirstory-native mediaelement-processed" controls preload="metadata" playsinline crossorigin="anonymous"<?php if ($poster): ?> poster="<?php print check_url($poster); ?>"<?php endif; ?>>
      <source src="<?php print check_url($media['mp4_url']); ?>" type="video/mp4">
      <track kind="captions" srclang="en" label="<?php print t('Transcript'); ?>" src="<?php print check_url($vtt_url); ?>" default>
    </video>
  <?php endif; ?>
</div>
