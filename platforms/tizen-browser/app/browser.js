(function () {
  'use strict';

  var MAX_TABS = 4;
  var STORAGE_KEY = 'tv-browser-bookmarks-v1';
  var tabs = [];
  var activeTabId = 0;
  var nextTabId = 1;
  var bookmarks = [];
  var address = document.getElementById('address');
  var frame = document.getElementById('pageFrame');
  var welcome = document.getElementById('welcome');
  var pageView = document.getElementById('pageView');
  var loadingNotice = document.getElementById('loadingNotice');
  var diagnosticsPanel = document.getElementById('diagnosticsPanel');
  var statusText = document.getElementById('statusText');

  function byId(id) { return document.getElementById(id); }

  function activeTab() {
    var i;
    for (i = 0; i < tabs.length; i += 1) {
      if (tabs[i].id === activeTabId) return tabs[i];
    }
    return null;
  }

  function safeStorageRead() {
    try {
      var raw = window.localStorage.getItem(STORAGE_KEY);
      var data = raw ? JSON.parse(raw) : [];
      if (Object.prototype.toString.call(data) !== '[object Array]') return [];
      return data.filter(function (item) {
        return item && typeof item.name === 'string' && typeof item.url === 'string';
      });
    } catch (error) {
      return [];
    }
  }

  function saveBookmarks() {
    try {
      window.localStorage.setItem(STORAGE_KEY, JSON.stringify(bookmarks));
    } catch (error) {
      setStatus('Bookmarks could not be saved on this device');
    }
  }

  function hostLabel(url) {
    var match = /^https?:\/\/([^\/?#]+)/i.exec(url || '');
    return match ? match[1].replace(/^www\./i, '') : 'New tab';
  }

  function normalizeAddress(value) {
    var text = String(value || '').replace(/^\s+|\s+$/g, '');
    var url;
    if (!text) return null;
    if (/^(javascript|data|file|blob):/i.test(text)) return null;
    if (/\s/.test(text)) {
      return 'https://www.google.com/search?q=' + encodeURIComponent(text);
    }
    if (!/^https?:\/\//i.test(text)) text = 'https://' + text;
    if (!/^https?:\/\/[^\/\s?#]+/i.test(text)) return null;
    try {
      if (typeof window.URL !== 'function') return null;
      url = new window.URL(text);
      if (url.protocol !== 'http:' && url.protocol !== 'https:') return null;
      return url.href;
    } catch (error) {
      return null;
    }
  }

  function setStatus(message) {
    if (statusText) statusText.textContent = message;
  }

  function showHome() {
    var tab = activeTab();
    welcome.hidden = false;
    pageView.hidden = true;
    loadingNotice.hidden = true;
    address.value = tab && tab.url ? tab.url : '';
    setStatus('Ready');
    renderTabs();
  }

  function showPage() {
    welcome.hidden = true;
    pageView.hidden = false;
    loadingNotice.hidden = false;
  }

  function rememberUrl(url) {
    var tab = activeTab();
    if (!tab) return false;
    tab.stack = tab.stack || [];
    if (typeof tab.stackIndex !== 'number') tab.stackIndex = tab.stack.length - 1;
    if (tab.stackIndex < tab.stack.length - 1) {
      tab.stack = tab.stack.slice(0, tab.stackIndex + 1);
    }
    if (tab.stackIndex < 0 || tab.stack[tab.stackIndex] !== url) {
      tab.stack.push(url);
      if (tab.stack.length > 20) tab.stack.shift();
      tab.stackIndex = tab.stack.length - 1;
    }
    tab.url = url;
    tab.name = hostLabel(url);
    address.value = url;
    renderTabs();
    return true;
  }

  function navigate(value) {
    var url = normalizeAddress(value);
    if (!url || !activeTab()) {
      setStatus('Enter a valid http or https address');
      address.focus();
      return;
    }
    rememberUrl(url);
    showPage();
    setStatus('Opening ' + hostLabel(url) + ' in embedded mode');
    frame.src = url;
  }

  function openExternal(value) {
    var tab = activeTab();
    var url = normalizeAddress(value || address.value || (tab && tab.url) || '');
    var api = window.tizen && window.tizen.application;
    var ApplicationControl = window.tizen && window.tizen.ApplicationControl;

    if (!url || !tab) {
      setStatus('Enter a valid website address first');
      address.focus();
      return;
    }

    rememberUrl(url);
    setStatus('Requesting TV Internet Browser…');

    if (api && typeof api.launchAppControl === 'function' &&
        typeof ApplicationControl === 'function') {
      try {
        var control = new ApplicationControl(
          'http://tizen.org/appcontrol/operation/view',
          url,
          null,
          null,
          null,
          null
        );
        api.launchAppControl(
          control,
          null,
          function () {
            setStatus('Opened in the TV Internet Browser: ' + hostLabel(url));
          },
          function (error) {
            var detail = error && error.message ? error.message : 'No compatible browser app found';
            setStatus('TV browser launch failed: ' + detail);
          },
          null
        );
        return;
      } catch (error) {
        setStatus('TV browser launch error: ' + (error.message || 'Unknown error'));
        return;
      }
    }

    try {
      var popup = window.open(url, '_blank');
      if (popup) setStatus('Opened website in a new browser window');
      else setStatus('This TV runtime does not expose the system-browser launch API');
    } catch (error) {
      setStatus('External browser is unavailable: ' + (error.message || 'Unknown error'));
    }
  }

  function createTab(url) {
    if (tabs.length >= MAX_TABS) {
      setStatus('Maximum of ' + MAX_TABS + ' tabs reached');
      return;
    }
    var tab = { id: nextTabId, name: 'New tab', url: '', stack: [], stackIndex: -1 };
    nextTabId += 1;
    tabs.push(tab);
    activeTabId = tab.id;
    if (url) navigate(url);
    else showHome();
    renderTabs();
  }

  function switchTab(id) {
    var i;
    for (i = 0; i < tabs.length; i += 1) {
      if (tabs[i].id === id) {
        activeTabId = id;
        if (tabs[i].url) {
          address.value = tabs[i].url;
          showPage();
          setStatus('Opening ' + tabs[i].name);
          frame.src = tabs[i].url;
        } else {
          showHome();
        }
        renderTabs();
        return;
      }
    }
  }

  function closeTab(id) {
    var i;
    if (tabs.length === 1) {
      tabs[0] = { id: nextTabId, name: 'New tab', url: '', stack: [], stackIndex: -1 };
      nextTabId += 1;
      activeTabId = tabs[0].id;
      showHome();
      renderTabs();
      return;
    }
    for (i = 0; i < tabs.length; i += 1) {
      if (tabs[i].id === id) {
        tabs.splice(i, 1);
        if (activeTabId === id) {
          activeTabId = tabs[Math.max(0, i - 1)].id;
          switchTab(activeTabId);
        }
        renderTabs();
        return;
      }
    }
  }

  function renderTabs() {
    var root = byId('tabs');
    var i;
    while (root.firstChild) root.removeChild(root.firstChild);
    for (i = 0; i < tabs.length; i += 1) {
      (function (tab) {
        var wrapper = document.createElement('div');
        var select = document.createElement('button');
        var close = document.createElement('button');
        wrapper.className = 'tab' + (tab.id === activeTabId ? ' active' : '');
        select.type = 'button';
        select.className = 'tab-select';
        select.textContent = tab.name;
        select.setAttribute('aria-label', 'Switch to ' + tab.name);
        close.type = 'button';
        close.className = 'tab-close';
        close.textContent = '×';
        close.setAttribute('aria-label', 'Close ' + tab.name);
        select.addEventListener('click', function () { switchTab(tab.id); });
        close.addEventListener('click', function () { closeTab(tab.id); });
        wrapper.appendChild(select);
        wrapper.appendChild(close);
        root.appendChild(wrapper);
      }(tabs[i]));
    }
  }

  function renderBookmarks() {
    var root = byId('bookmarkList');
    var count = byId('bookmarkCount');
    var i;
    while (root.firstChild) root.removeChild(root.firstChild);
    count.textContent = bookmarks.length + ' saved';
    if (!bookmarks.length) {
      var empty = document.createElement('p');
      empty.className = 'empty-state';
      empty.textContent = 'Your saved websites will appear here.';
      root.appendChild(empty);
      return;
    }
    for (i = 0; i < bookmarks.length; i += 1) {
      (function (item) {
        var button = document.createElement('button');
        button.type = 'button';
        button.className = 'bookmark-item';
        button.textContent = item.name;
        button.addEventListener('click', function () { openExternal(item.url); });
        root.appendChild(button);
      }(bookmarks[i]));
    }
  }

  function addBookmark() {
    var tab = activeTab();
    var i;
    if (!tab || !tab.url) {
      setStatus('Open a website before saving a bookmark');
      return;
    }
    for (i = 0; i < bookmarks.length; i += 1) {
      if (bookmarks[i].url === tab.url) {
        setStatus('This website is already bookmarked');
        return;
      }
    }
    bookmarks.unshift({ name: tab.name, url: tab.url });
    if (bookmarks.length > 20) bookmarks.pop();
    saveBookmarks();
    renderBookmarks();
    setStatus('Bookmark saved');
  }

  function goBack() {
    var tab = activeTab();
    if (!tab) return;
    if (tab.stackIndex <= 0) {
      if (!pageView.hidden) {
        try { frame.contentWindow.history.back(); } catch (error) {}
      } else {
        showHome();
      }
      setStatus('Back');
      return;
    }
    tab.stackIndex -= 1;
    tab.url = tab.stack[tab.stackIndex];
    tab.name = hostLabel(tab.url);
    address.value = tab.url;
    showPage();
    loadingNotice.hidden = false;
    frame.src = tab.url;
    setStatus('Back');
    renderTabs();
  }

  function goForward() {
    var tab = activeTab();
    if (!tab || tab.stackIndex >= tab.stack.length - 1) {
      setStatus('No forward page in this tab');
      return;
    }
    tab.stackIndex += 1;
    tab.url = tab.stack[tab.stackIndex];
    tab.name = hostLabel(tab.url);
    address.value = tab.url;
    showPage();
    loadingNotice.hidden = false;
    frame.src = tab.url;
    setStatus('Forward');
    renderTabs();
  }

  function reloadPage() {
    var tab = activeTab();
    if (!tab || !tab.url) {
      showHome();
      return;
    }
    loadingNotice.hidden = false;
    try {
      frame.contentWindow.location.reload();
      setStatus('Reloading embedded page');
    } catch (error) {
      frame.src = tab.url;
      setStatus('Reloading ' + tab.name);
    }
  }

  function openDiagnostics() {
    diagnosticsPanel.hidden = false;
    byId('closeDiagnostics').focus();
  }

  function capability(name, supported) {
    return { name: name, supported: !!supported };
  }

  function getCapabilities() {
    var canvas = document.createElement('canvas');
    var canvas2 = document.createElement('canvas');
    var gl = null;
    var gl2 = null;
    var video = document.createElement('video');
    var audio = document.createElement('audio');
    try { gl = canvas.getContext('webgl') || canvas.getContext('experimental-webgl'); } catch (error) {}
    try { gl2 = canvas2.getContext('webgl2'); } catch (error) {}
    var gamepad = !!(navigator.getGamepads || navigator.webkitGetGamepads);
    var audioContext = !!(window.AudioContext || window.webkitAudioContext);
    return [
      capability('WebGL', !!gl),
      capability('WebGL 2', !!gl2),
      capability('WebRTC', !!window.RTCPeerConnection),
      capability('WebAudio', audioContext),
      capability('WebAssembly', !!window.WebAssembly),
      capability('Gamepad API', gamepad),
      capability('MediaRecorder', !!window.MediaRecorder),
      capability('Service Worker', !!navigator.serviceWorker),
      capability('H.264 video', !!(video.canPlayType && video.canPlayType('video/mp4; codecs="avc1.42E01E"'))),
      capability('WebM / Opus', !!(audio.canPlayType && audio.canPlayType('audio/webm; codecs="opus"'))),
      capability('Pointer Events', !!window.PointerEvent),
      capability('Touch Events', 'ontouchstart' in window),
      capability('Tizen app handoff', !!(window.tizen && window.tizen.application &&
        typeof window.tizen.application.launchAppControl === 'function'))
    ];
  }

  function renderDiagnostics() {
    var ua = navigator.userAgent || 'Unavailable';
    var chrome = /(?:Chrome|Chromium)\/([0-9.]+)/i.exec(ua);
    var grid = byId('capabilityGrid');
    var entries = getCapabilities();
    var i;
    byId('userAgent').textContent = ua;
    byId('engineSummary').textContent = chrome ?
      'User-Agent Chrome token: ' + chrome[1] + ' (not independent engine verification)' :
      'Samsung Tizen Web Runtime; Chrome token not reported';
    byId('engineBadge').textContent = chrome ? 'UA Chrome ' + chrome[1] : 'Tizen Web Runtime';
    while (grid.firstChild) grid.removeChild(grid.firstChild);
    for (i = 0; i < entries.length; i += 1) {
      var row = document.createElement('div');
      var label = document.createElement('span');
      var value = document.createElement('strong');
      row.className = 'capability';
      label.textContent = entries[i].name;
      value.className = entries[i].supported ? 'yes' : 'no';
      value.textContent = entries[i].supported ? 'SUPPORTED' : 'NOT DETECTED';
      row.appendChild(label);
      row.appendChild(value);
      grid.appendChild(row);
    }
  }

  byId('addressForm').addEventListener('submit', function (event) {
    event.preventDefault();
    navigate(address.value);
  });
  byId('newTab').addEventListener('click', function () { createTab(); });
  byId('back').addEventListener('click', goBack);
  byId('forward').addEventListener('click', goForward);
  byId('reload').addEventListener('click', reloadPage);
  byId('home').addEventListener('click', showHome);
  byId('openExternal').addEventListener('click', function () { openExternal(); });
  byId('bookmark').addEventListener('click', addBookmark);
  byId('diagnostics').addEventListener('click', openDiagnostics);
  byId('openDiagnostics').addEventListener('click', openDiagnostics);
  byId('closeDiagnostics').addEventListener('click', function () { diagnosticsPanel.hidden = true; });

  var quickLinks = document.querySelectorAll('[data-url]');
  var q;
  for (q = 0; q < quickLinks.length; q += 1) {
    quickLinks[q].addEventListener('click', function () {
      var url = this.getAttribute('data-url');
      if (this.getAttribute('data-external') === 'true') openExternal(url);
      else navigate(url);
    });
  }

  frame.addEventListener('load', function () {
    loadingNotice.hidden = true;
    setStatus('Embedded load finished. If blank or blocked, press ↗ to open in TV Internet Browser.');
  });

  frame.addEventListener('error', function () {
    loadingNotice.hidden = true;
    setStatus('Embedded page failed. Press ↗ to try the TV Internet Browser.');
  });

  function moveRemoteFocus(direction) {
    var scope = diagnosticsPanel.hidden ? document : diagnosticsPanel;
    var nodes = scope.querySelectorAll('button:not([disabled]), input:not([disabled])');
    var current = document.activeElement;
    var currentRect;
    var currentX;
    var currentY;
    var best = null;
    var bestScore = Infinity;
    var i;

    if (current === address) return false;
    if (!current || current === document.body || current === document.documentElement) {
      for (i = 0; i < nodes.length; i += 1) {
        if (nodes[i].getBoundingClientRect().width > 0) {
          nodes[i].focus();
          return true;
        }
      }
      return false;
    }

    currentRect = current.getBoundingClientRect();
    if (!currentRect.width || !currentRect.height) return false;
    currentX = currentRect.left + currentRect.width / 2;
    currentY = currentRect.top + currentRect.height / 2;

    for (i = 0; i < nodes.length; i += 1) {
      var rect = nodes[i].getBoundingClientRect();
      var x = rect.left + rect.width / 2;
      var y = rect.top + rect.height / 2;
      var dx = x - currentX;
      var dy = y - currentY;
      var primary;
      var secondary;
      var score;
      if (nodes[i] === current || !rect.width || !rect.height) continue;
      if (direction === 'left' && dx >= -2) continue;
      if (direction === 'right' && dx <= 2) continue;
      if (direction === 'up' && dy >= -2) continue;
      if (direction === 'down' && dy <= 2) continue;
      primary = (direction === 'left' || direction === 'right') ? Math.abs(dx) : Math.abs(dy);
      secondary = (direction === 'left' || direction === 'right') ? Math.abs(dy) : Math.abs(dx);
      score = primary + secondary * 2.2;
      if (score < bestScore) {
        bestScore = score;
        best = nodes[i];
      }
    }
    if (!best) return false;
    best.focus();
    return true;
  }

  document.addEventListener('keydown', function (event) {
    var key = event.keyCode || event.which;
    if (key >= 37 && key <= 40 && document.activeElement !== address) {
      var directions = { 37: 'left', 38: 'up', 39: 'right', 40: 'down' };
      if (moveRemoteFocus(directions[key])) {
        event.preventDefault();
        return;
      }
    }
    if (key === 10009 || key === 461) {
      if (!diagnosticsPanel.hidden) {
        diagnosticsPanel.hidden = true;
        event.preventDefault();
      } else if (document.activeElement === address) {
        address.blur();
        event.preventDefault();
      } else if (!pageView.hidden) {
        goBack();
        event.preventDefault();
      }
    }
  });

  document.addEventListener('tizenhwkey', function (event) {
    if (event.keyName === 'back') {
      if (!diagnosticsPanel.hidden) diagnosticsPanel.hidden = true;
      else if (!pageView.hidden) goBack();
      else if (document.activeElement === address) address.blur();
      else showHome();
    }
  });

  bookmarks = safeStorageRead();
  createTab();
  renderBookmarks();
  renderDiagnostics();
}());
