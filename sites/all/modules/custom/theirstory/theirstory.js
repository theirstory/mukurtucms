/**
 * TheirStory item page behaviours:
 * - the TheirStory index as Mux Player chapters;
 * - clicking a timecode, transcript word or index section seeks the player
 *   (keeping it playing or paused);
 * - tabs under the player (Metadata, Index, Transcript);
 * - the interactive transcript (follows playback, click to seek, search);
 * - the searchable index (highlights the section being played).
 */
(function ($) {
  // Mux Player when streaming, else the browser's player for a local copy.
  function player() {
    return document.querySelector('.theirstory-player mux-player, .theirstory-player video.theirstory-player__native, .theirstory-player audio.theirstory-player__native');
  }

  // Jump to a moment without changing play/pause: a paused player stays
  // paused at the new spot, a playing one carries on from there.
  function seek(t) {
    var media = player();
    if (media) {
      media.currentTime = t;
    }
  }

  // Lowercase, without punctuation, so "Linux," matches a search for "linux".
  var stripRe;
  try {
    stripRe = new RegExp('[^\\p{L}\\p{N}]', 'gu');
  }
  catch (e) {
    stripRe = /[^\w]/g;
  }
  function norm(s) {
    return s.toLowerCase().replace(stripRe, '');
  }

  var reduceMotion = !!(window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches);

  function escapeHtml(s) {
    return s.replace(/[&<>"]/g, function (c) {
      return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c];
    });
  }

  // Index of the last start time at or before t (-1 before the first).
  function lastAtOrBefore(times, t) {
    var lo = 0;
    var hi = times.length - 1;
    var found = -1;
    while (lo <= hi) {
      var mid = (lo + hi) >> 1;
      if (times[mid] <= t) {
        found = mid;
        lo = mid + 1;
      }
      else {
        hi = mid - 1;
      }
    }
    return found;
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
        $(this).attr({ role: 'button', tabindex: 0, title: Drupal.t('Go to this moment') });
      }).bind('click keydown', function (e) {
        if (e.type === 'keydown' && e.which !== 13 && e.which !== 32) {
          return;
        }
        e.preventDefault();
        var media = player();
        if (!media) {
          return;
        }
        seek(parseFloat($(this).data('start')) || 0);
        // The tabs sit under the player; elsewhere, bring the player into view.
        if (!$(this).closest('.ts-tabs').length) {
          $('html, body').animate({ scrollTop: $(media).offset().top - 80 }, 200);
        }
      });
    }
  };

  /**
   * Tabs: arrow keys move between them, and #transcript / #index in the URL
   * opens that tab. Showing a panel fires "ts:shown" on it.
   */
  Drupal.behaviors.theirstoryTabs = {
    attach: function (context) {
      $('.ts-tabs', context).once('ts-tabs').each(function () {
        var root = this;
        var tabs = [].slice.call(root.querySelectorAll('[role="tab"]'));
        var panels = [].slice.call(root.querySelectorAll('[role="tabpanel"]'));

        function select(tab, focus, remember) {
          tabs.forEach(function (t) {
            var on = t === tab;
            t.setAttribute('aria-selected', on ? 'true' : 'false');
            t.tabIndex = on ? 0 : -1;
          });
          panels.forEach(function (p) {
            var on = p.getAttribute('data-tab') === tab.getAttribute('data-tab');
            p.hidden = !on;
            if (on) {
              p.dispatchEvent(new CustomEvent('ts:shown'));
            }
          });
          if (focus) {
            tab.focus();
          }
          if (remember && window.history && history.replaceState) {
            history.replaceState(null, '', '#' + tab.getAttribute('data-tab'));
          }
        }

        tabs.forEach(function (tab, i) {
          tab.addEventListener('click', function () {
            select(tab, false, true);
          });
          tab.addEventListener('keydown', function (e) {
            var to = { 37: i - 1, 39: i + 1, 36: 0, 35: tabs.length - 1 }[e.which];
            if (to !== undefined) {
              e.preventDefault();
              select(tabs[(to + tabs.length) % tabs.length], true, true);
            }
          });
        });

        var hash = window.location.hash.slice(1);
        tabs.forEach(function (tab) {
          if (hash && tab.getAttribute('data-tab') === hash) {
            select(tab, false, false);
          }
        });
      });
    }
  };

  /**
   * Interactive transcript: highlights the word being spoken and keeps it in
   * view, seeks when a word is clicked, and searches the transcript.
   */
  Drupal.behaviors.theirstoryTranscript = {
    attach: function (context) {
      $('.ts-transcript', context).once('ts-transcript').each(function () {
        var media = player();
        if (media) {
          initTranscript(this, media);
        }
      });
    }
  };

  function initTranscript(root, media) {
    var body = root.querySelector('.ts-transcript__body');
    var followBtn = root.querySelector('.ts-follow');
    var input = root.querySelector('.ts-query');
    var countEl = root.querySelector('.ts-count');
    var prevBtn = root.querySelector('.ts-prev');
    var nextBtn = root.querySelector('.ts-next');
    var panel = $(root).closest('[role="tabpanel"]').get(0);
    var spans = body.querySelectorAll('span[data-s]');
    var n = spans.length;
    var times = new Array(n);
    var words = new Array(n);
    for (var i = 0; i < n; i++) {
      times[i] = parseFloat(spans[i].getAttribute('data-s'));
      words[i] = norm(spans[i].textContent);
    }

    // --- Following playback -------------------------------------------
    var current = -1;
    var activePara = null;
    var following = true;
    var frame = null;

    // Small moves glide; long jumps (a click far away, a search hit) are
    // instant, as a smooth scroll through a long transcript takes seconds.
    function scrollBodyTo(top) {
      top = Math.max(0, top);
      var smooth = Math.abs(top - body.scrollTop) < body.clientHeight && !reduceMotion;
      if (body.scrollTo) {
        body.scrollTo({ top: top, behavior: smooth ? 'smooth' : 'auto' });
      }
      else {
        body.scrollTop = top;
      }
    }

    function scrollToSpan(span, force) {
      var top = span.offsetTop;
      var view = body.scrollTop;
      var h = body.clientHeight;
      if (!h) {
        return;
      }
      // Only move when the word leaves the middle of the panel, so the text
      // doesn't jitter on every word.
      if (force || top < view + h * 0.15 || top > view + h * 0.6) {
        scrollBodyTo(top - h * 0.3);
      }
    }

    function update() {
      var i = lastAtOrBefore(times, media.currentTime || 0);
      if (i === current) {
        return;
      }
      if (current >= 0) {
        spans[current].classList.remove('is-current');
      }
      current = i;
      var para = i >= 0 ? spans[i].parentNode : null;
      if (para !== activePara) {
        if (activePara) {
          activePara.classList.remove('is-active');
        }
        if (para) {
          para.classList.add('is-active');
        }
        activePara = para;
      }
      if (i >= 0) {
        spans[i].classList.add('is-current');
        if (following) {
          scrollToSpan(spans[i], false);
        }
      }
    }

    function loop() {
      update();
      frame = window.requestAnimationFrame(loop);
    }
    media.addEventListener('play', function () {
      if (frame === null) {
        loop();
      }
    });
    ['pause', 'ended', 'emptied'].forEach(function (type) {
      media.addEventListener(type, function () {
        if (frame !== null) {
          window.cancelAnimationFrame(frame);
          frame = null;
        }
        update();
      });
    });
    media.addEventListener('seeked', update);
    media.addEventListener('timeupdate', function () {
      if (frame === null) {
        update();
      }
    });

    // When the Transcript tab is opened, show where playback is.
    if (panel) {
      panel.addEventListener('ts:shown', function () {
        if (current >= 0 && following && !matches.length) {
          scrollToSpan(spans[current], true);
        }
      });
    }

    // keepScroll: following resumes from a click that also seeks; the seek
    // brings the new word into view, so don't jump to the old one first.
    function setFollowing(on, keepScroll) {
      following = on;
      followBtn.setAttribute('aria-pressed', on ? 'true' : 'false');
      followBtn.textContent = on ? Drupal.t('Follow along') : Drupal.t('Resume following');
      if (on && current >= 0 && !keepScroll) {
        scrollToSpan(spans[current], true);
      }
    }
    followBtn.addEventListener('click', function () {
      setFollowing(!following);
    });
    // Reading ahead or back pauses following until the reader resumes it.
    var stopFollowing = function () {
      if (following && !media.paused) {
        setFollowing(false);
      }
    };
    body.addEventListener('wheel', stopFollowing, { passive: true });
    body.addEventListener('touchmove', stopFollowing, { passive: true });
    body.addEventListener('keydown', function (e) {
      if ([33, 34, 35, 36, 38, 40].indexOf(e.which) !== -1) {
        stopFollowing();
      }
    });

    // Click a word to go to it (but not while selecting text to copy).
    body.addEventListener('click', function (e) {
      var t = e.target;
      if (!t.hasAttribute || !t.hasAttribute('data-s')) {
        return;
      }
      var sel = window.getSelection && window.getSelection();
      if (sel && !sel.isCollapsed) {
        return;
      }
      seek(parseFloat(t.getAttribute('data-s')));
      setFollowing(true, true);
    });

    // --- Chapters down the left --------------------------------------
    // The chapter at the reading position (30% down the text) is highlighted,
    // so it tracks playback when following and the reader when scrolling.
    var rail = root.querySelector('.ts-chapters');
    var items = root.querySelectorAll('.ts-chapters__item');
    var heads = body.querySelectorAll('.ts-transcript__chapter');
    var chapter = -1;
    var spyFrame = null;

    function spy() {
      spyFrame = null;
      var pos = body.scrollTop + body.clientHeight * 0.3;
      var c = 0;
      for (var h = 0; h < heads.length && heads[h].offsetTop <= pos; h++) {
        c = h;
      }
      if (c === chapter || !items[c]) {
        return;
      }
      if (chapter >= 0) {
        items[chapter].classList.remove('is-active');
        items[chapter].removeAttribute('aria-current');
      }
      chapter = c;
      items[c].classList.add('is-active');
      items[c].setAttribute('aria-current', 'true');
      // Keep the highlighted chapter in view in the list.
      var top = items[c].offsetTop;
      if (top < rail.scrollTop || top + items[c].offsetHeight > rail.scrollTop + rail.clientHeight) {
        rail.scrollTop = Math.max(0, top - rail.clientHeight * 0.3);
      }
    }

    if (rail && heads.length) {
      body.addEventListener('scroll', function () {
        if (spyFrame === null) {
          spyFrame = window.requestAnimationFrame(spy);
        }
      }, { passive: true });
      [].forEach.call(items, function (item, i) {
        item.addEventListener('click', function () {
          var t = parseFloat(item.getAttribute('data-start'));
          if (heads[i]) {
            scrollBodyTo(heads[i].offsetTop - 8);
            // Play from the first word under the heading (index and word
            // times are set separately, so they can differ by a second).
            var first = heads[i].nextElementSibling && heads[i].nextElementSibling.querySelector('span[data-s]');
            if (first) {
              t = parseFloat(first.getAttribute('data-s'));
            }
          }
          seek(t);
          setFollowing(true, true);
        });
      });
      if (panel) {
        panel.addEventListener('ts:shown', spy);
      }
    }

    // --- Search ----------------------------------------------------------
    var matches = [];
    var matchLen = 0;
    var at = -1;
    var timer = null;

    function mark(k, cls, on) {
      for (var j = matches[k]; j < matches[k] + matchLen; j++) {
        spans[j].classList[on ? 'add' : 'remove'](cls);
      }
    }

    function clearMatches() {
      for (var k = 0; k < matches.length; k++) {
        mark(k, 'is-match', false);
      }
      if (at >= 0) {
        mark(at, 'is-match-current', false);
      }
      matches = [];
      at = -1;
    }

    function show(k) {
      if (at >= 0) {
        mark(at, 'is-match-current', false);
      }
      at = k;
      mark(at, 'is-match-current', true);
      countEl.textContent = Drupal.t('@i of @n', { '@i': at + 1, '@n': matches.length });
      setFollowing(false);
      scrollToSpan(spans[matches[at]], true);
    }

    function search() {
      clearMatches();
      var terms = input.value.split(/\s+/).map(norm).filter(Boolean);
      var enough = terms.length > 1 || (terms[0] && terms[0].length > 1);
      if (enough) {
        matchLen = terms.length;
        var last = terms.length - 1;
        for (var i = 0; i + last < n; i++) {
          var ok = true;
          for (var k = 0; k <= last && ok; k++) {
            // The last term may be partly typed: match it as a prefix.
            ok = k === last ? words[i + k].indexOf(terms[k]) === 0 : words[i + k] === terms[k];
          }
          if (ok) {
            matches.push(i);
          }
        }
        for (var m = 0; m < matches.length; m++) {
          mark(m, 'is-match', true);
        }
      }
      prevBtn.disabled = nextBtn.disabled = matches.length === 0;
      countEl.textContent = !enough ? '' : matches.length ? Drupal.t('@n found', { '@n': matches.length }) : Drupal.t('No matches');
      if (matches.length) {
        // Start from the first match after the current playback position.
        var from = 0;
        while (from < matches.length && matches[from] < current) {
          from++;
        }
        show(from % matches.length);
      }
    }

    function step(d) {
      if (matches.length) {
        show((at + d + matches.length) % matches.length);
      }
    }

    input.addEventListener('input', function () {
      window.clearTimeout(timer);
      timer = window.setTimeout(search, 150);
    });
    input.addEventListener('keydown', function (e) {
      if (e.which === 13) {
        e.preventDefault();
        window.clearTimeout(timer);
        if (!matches.length) {
          search();
        }
        else {
          step(e.shiftKey ? -1 : 1);
        }
      }
      else if (e.which === 27) {
        input.value = '';
        search();
      }
    });
    prevBtn.addEventListener('click', function () {
      step(-1);
    });
    nextBtn.addEventListener('click', function () {
      step(1);
    });

    update();
    if (rail && heads.length) {
      spy();
    }
  }

  /**
   * Index: highlights the section being played, and filters sections to
   * those matching every search word (in title, synopsis or keywords).
   */
  Drupal.behaviors.theirstoryIndex = {
    attach: function (context) {
      $('.ts-index', context).once('ts-index').each(function () {
        initIndex(this, player());
      });
    }
  };

  function initIndex(root, media) {
    var input = root.querySelector('.ts-query');
    var countEl = root.querySelector('.ts-count');
    var empty = root.querySelector('.ts-index__empty');
    var segs = [].slice.call(root.querySelectorAll('.ts-index__seg'));
    var times = segs.map(function (li) {
      return parseFloat(li.getAttribute('data-start'));
    });
    var texts = segs.map(function (li) {
      return [].slice.call(li.querySelectorAll('.ts-text')).map(function (el) {
        return { el: el, text: el.textContent };
      });
    });
    var haystacks = texts.map(function (parts) {
      return parts.map(function (p) {
        return p.text.toLowerCase();
      }).join(' \n ');
    });

    var active = -1;
    function update() {
      var i = lastAtOrBefore(times, media.currentTime || 0);
      if (i !== active) {
        if (active >= 0) {
          segs[active].classList.remove('is-active');
        }
        active = i;
        if (i >= 0) {
          segs[i].classList.add('is-active');
        }
      }
    }
    if (media) {
      media.addEventListener('timeupdate', update);
      media.addEventListener('seeked', update);
    }

    // The whole section is clickable, not just its timecode (which handles
    // its own clicks and the keyboard). Not while selecting text to copy.
    segs.forEach(function (li) {
      li.addEventListener('click', function (e) {
        if ($(e.target).closest('.theirstory-time, a').length) {
          return;
        }
        var sel = window.getSelection && window.getSelection();
        if (sel && !sel.isCollapsed) {
          return;
        }
        seek(parseFloat(li.getAttribute('data-start')) || 0);
      });
    });

    function highlight(part, re) {
      if (!re) {
        part.el.textContent = part.text;
        return;
      }
      // split() with a capturing group puts the matches at odd indexes.
      part.el.innerHTML = part.text.split(re).map(function (s, i) {
        return i % 2 ? '<mark>' + escapeHtml(s) + '</mark>' : escapeHtml(s);
      }).join('');
    }

    var timer = null;
    function search() {
      var terms = input.value.toLowerCase().split(/\s+/).filter(Boolean);
      var re = terms.length ? new RegExp('(' + terms.map(function (t) {
        return t.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
      }).join('|') + ')', 'gi') : null;
      var shown = 0;
      segs.forEach(function (li, i) {
        var ok = terms.every(function (t) {
          return haystacks[i].indexOf(t) !== -1;
        });
        li.hidden = !ok;
        if (ok) {
          shown++;
        }
        texts[i].forEach(function (part) {
          highlight(part, ok ? re : null);
        });
      });
      empty.hidden = shown > 0;
      countEl.textContent = terms.length ? Drupal.t('@n of @total sections', { '@n': shown, '@total': segs.length }) : '';
    }
    input.addEventListener('input', function () {
      window.clearTimeout(timer);
      timer = window.setTimeout(search, 120);
    });
    input.addEventListener('keydown', function (e) {
      if (e.which === 27) {
        input.value = '';
        search();
      }
      else if (e.which === 13) {
        e.preventDefault();
      }
    });
    if (media) {
      update();
    }
  }
})(jQuery);
