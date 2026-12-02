/**
 * Clicking a timecode in the index or transcript seeks the TheirStory player.
 */
(function ($) {
  Drupal.behaviors.theirstorySeek = {
    attach: function (context) {
      $('.theirstory-time', context).once('theirstory-seek').each(function () {
        $(this).attr({ role: 'button', tabindex: 0, title: Drupal.t('Play from here') });
      }).bind('click keydown', function (e) {
        if (e.type === 'keydown' && e.which !== 13 && e.which !== 32) {
          return;
        }
        e.preventDefault();
        var media = $('.theirstory-player video, .theirstory-player audio').get(0);
        if (!media) {
          return;
        }
        media.currentTime = parseFloat($(this).data('start')) || 0;
        media.play();
        $('html, body').animate({ scrollTop: $(media).offset().top - 80 }, 200);
      });
    }
  };
})(jQuery);
