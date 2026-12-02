/**
 * TheirStory player behaviours:
 * - adds the TheirStory index to Mux Player as chapters;
 * - clicking a timecode in the index or transcript seeks the player.
 */
(function ($) {
  function player() {
    return $('.theirstory-player mux-player').get(0);
  }

  Drupal.behaviors.theirstoryChapters = {
    attach: function (context) {
      $('.theirstory-player mux-player', context).once('theirstory-chapters').each(function () {
        var el = this;
        var chapters = [];
        try {
          chapters = JSON.parse(el.getAttribute('data-chapters') || '[]');
        }
        catch (e) {}
        if (!chapters.length) {
          return;
        }
        var add = function () {
          if (typeof el.addChapters === 'function') {
            el.addChapters(chapters.map(function (c) {
              return { startTime: c.start, value: c.title };
            }));
          }
        };
        // Chapters need the media's duration; wait for metadata.
        if (el.readyState >= 1) {
          add();
        }
        else {
          el.addEventListener('loadedmetadata', add, { once: true });
        }
      });
    }
  };

  Drupal.behaviors.theirstorySeek = {
    attach: function (context) {
      $('.theirstory-time', context).once('theirstory-seek').each(function () {
        $(this).attr({ role: 'button', tabindex: 0, title: Drupal.t('Play from here') });
      }).bind('click keydown', function (e) {
        if (e.type === 'keydown' && e.which !== 13 && e.which !== 32) {
          return;
        }
        e.preventDefault();
        var media = player();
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
