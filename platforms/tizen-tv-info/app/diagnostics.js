(function () {
  "use strict";
  var report = {};
  var scanStarted = 0;

  function has(value) { return value !== undefined && value !== null && value !== ""; }

  function safeCall(object, method, args) {
    try {
      if (!object || typeof object[method] !== "function") return { value: null, status: "Not exposed" };
      return { value: object[method].apply(object, args || []), status: "OK" };
    } catch (error) {
      return { value: null, status: (error && error.name ? error.name : "Error") +
        (error && error.message ? ": " + error.message : "") };
    }
  }

  function safeProperty(object, property) {
    try {
      if (!object || !(property in object)) return { value: null, status: "Not exposed" };
      var value = object[property];
      return { value: typeof value === "function" ? "[function]" : value, status: "OK" };
    } catch (error) { return { value: null, status: "Blocked" }; }
  }

  function clean(value, depth) {
    if (depth > 4) return "[depth limit]";
    if (value === null || value === undefined) return value;
    if (typeof value === "string" || typeof value === "number" || typeof value === "boolean") return value;
    if (typeof value === "function") return "[function]";
    if (Array.isArray(value)) return value.slice(0, 50).map(function (entry) { return clean(entry, depth + 1); });
    if (typeof value === "object") {
      var output = {};
      var keys = [];
      try { keys = Object.keys(value).slice(0, 80); } catch (error) { return "[unreadable object]"; }
      keys.forEach(function (key) {
        if (/duid|serial|mac(address)?|imei|imsi|uuid|password|token|secret|ssid|ip(address)?|bssid/i.test(key)) {
          output[key] = "[redacted]";
          return;
        }
        try { output[key] = clean(value[key], depth + 1); } catch (error) { output[key] = "[blocked]"; }
      });
      return output;
    }
    return String(value);
  }

  function getCapability(name) {
    try {
      if (window.tizen && tizen.systeminfo && typeof tizen.systeminfo.getCapability === "function") {
        return { value: tizen.systeminfo.getCapability(name), status: "OK" };
      }
      return { value: null, status: "Tizen SystemInfo unavailable" };
    } catch (error) { return { value: null, status: error.name || "Unavailable" }; }
  }

  function getSystemProperty(name) {
    return new Promise(function (resolve) {
      try {
        if (!window.tizen || !tizen.systeminfo || typeof tizen.systeminfo.getPropertyValue !== "function") {
          resolve({ value: null, status: "Tizen SystemInfo unavailable" });
          return;
        }
        var done = false;
        var timer = setTimeout(function () {
          if (!done) { done = true; resolve({ value: null, status: "Timed out / unsupported" }); }
        }, 1800);
        tizen.systeminfo.getPropertyValue(name, function (result) {
          if (done) return;
          done = true;
          clearTimeout(timer);
          resolve({ value: clean(result, 0), status: "OK" });
        }, function (error) {
          if (done) return;
          done = true;
          clearTimeout(timer);
          resolve({ value: null, status: (error && error.name) || "Unavailable" });
        });
      } catch (error) { resolve({ value: null, status: (error && error.name) || "Unavailable" }); }
    });
  }

  function parseToken(pattern, ua) {
    var match = pattern.exec(ua || "");
    return match ? match[1] : "Not present in User-Agent";
  }

  function inspectBrowser() {
    var ua = navigator.userAgent || "Unavailable";
    var chromeVersion = parseToken(/(?:Chrome|Chromium|CriOS)\/([\d.]+)/i, ua);
    var webkitVersion = parseToken(/AppleWebKit\/([\d.]+)/i, ua);
    var chromiumLike = chromeVersion !== "Not present in User-Agent";
    var blinkSignal = chromiumLike && webkitVersion !== "Not present in User-Agent";
    return {
      browserTokens: {
        chromiumOrChromeVersion: chromeVersion,
        appleWebKitVersion: webkitVersion,
        edgeVersion: parseToken(/Edg\/([\d.]+)/i, ua),
        samsungBrowserVersion: parseToken(/SamsungBrowser\/([\d.]+)/i, ua),
        firefoxVersion: parseToken(/Firefox\/([\d.]+)/i, ua),
        operaVersion: parseToken(/(?:OPR|Opera)\/([\d.]+)/i, ua)
      },
      engineAssessment: {
        chromiumUserAgentTokenPresent: chromiumLike,
        blinkLikelyFromChromiumUserAgent: blinkSignal,
        blinkExactVersion: "Not separately exposed by standard Web APIs",
        v8LikelyFamily: chromiumLike ? "V8 is normally paired with Chromium/Blink; not directly verified here" : "Not identifiable from this User-Agent",
        v8ExactVersion: "Not exposed to ordinary web applications",
        confidence: blinkSignal ? "Chromium/Blink signal from User-Agent; not native engine attestation" : "Insufficient User-Agent evidence"
      },
      navigator: {
        userAgent: ua,
        appName: safeProperty(navigator, "appName"),
        appCodeName: safeProperty(navigator, "appCodeName"),
        appVersion: safeProperty(navigator, "appVersion"),
        platform: safeProperty(navigator, "platform"),
        vendor: safeProperty(navigator, "vendor"),
        product: safeProperty(navigator, "product"),
        productSub: safeProperty(navigator, "productSub"),
        language: safeProperty(navigator, "language"),
        languages: safeProperty(navigator, "languages"),
        onLine: safeProperty(navigator, "onLine"),
        cookieEnabled: safeProperty(navigator, "cookieEnabled"),
        hardwareConcurrency: safeProperty(navigator, "hardwareConcurrency"),
        deviceMemoryGiB: safeProperty(navigator, "deviceMemory"),
        maxTouchPoints: safeProperty(navigator, "maxTouchPoints"),
        userAgentDataPresent: !!navigator.userAgentData,
        windowChromeObject: !!window.chrome,
        tizenObject: !!window.tizen,
        webapisObject: !!window.webapis
      },
      clientHints: "Collecting User-Agent Client Hints"
    };
  }

  function inspectGraphics() {
    var result = { webgl1Available: false, webgl2Available: false, webgpuAvailable: !!navigator.gpu,
      canvas2dAvailable: false, webgl1: null, webgl2: null };
    try { result.canvas2dAvailable = !!document.createElement("canvas").getContext("2d"); } catch (error) {}
    function readContext(version) {
      var canvas = document.createElement("canvas");
      var gl = null;
      try { gl = version === 2 ? canvas.getContext("webgl2") :
        (canvas.getContext("webgl") || canvas.getContext("experimental-webgl")); } catch (error) {}
      if (!gl) return null;
      var info = {};
      try {
        var debug = gl.getExtension("WEBGL_debug_renderer_info");
        info.vendor = debug ? gl.getParameter(debug.UNMASKED_VENDOR_WEBGL) : gl.getParameter(gl.VENDOR);
        info.renderer = debug ? gl.getParameter(debug.UNMASKED_RENDERER_WEBGL) : gl.getParameter(gl.RENDERER);
        info.version = gl.getParameter(gl.VERSION);
        info.shadingLanguageVersion = gl.getParameter(gl.SHADING_LANGUAGE_VERSION);
        info.maxTextureSize = gl.getParameter(gl.MAX_TEXTURE_SIZE);
        info.maxCubeMapTextureSize = gl.getParameter(gl.MAX_CUBE_MAP_TEXTURE_SIZE);
        info.maxRenderBufferSize = gl.getParameter(gl.MAX_RENDERBUFFER_SIZE);
        info.maxVertexAttributes = gl.getParameter(gl.MAX_VERTEX_ATTRIBS);
        info.maxTextureImageUnits = gl.getParameter(gl.MAX_TEXTURE_IMAGE_UNITS);
        info.maxCombinedTextureImageUnits = gl.getParameter(gl.MAX_COMBINED_TEXTURE_IMAGE_UNITS);
        info.maxViewportDimensions = gl.getParameter(gl.MAX_VIEWPORT_DIMS);
        info.extensionsCount = (gl.getSupportedExtensions() || []).length;
        info.debugRendererInfoExtension = !!debug;
      } catch (error) { info.queryError = error.name || "Error"; }
      return info;
    }
    result.webgl2 = readContext(2);
    result.webgl2Available = !!result.webgl2;
    result.webgl1 = readContext(1);
    result.webgl1Available = !!result.webgl1;
    return result;
  }

  function inspectMedia() {
    var video = document.createElement("video");
    var audio = document.createElement("audio");
    var videoTypes = [
      "video/mp4; codecs=\"avc1.42E01E\"", "video/mp4; codecs=\"avc1.640028\"",
      "video/mp4; codecs=\"hev1.1.6.L93.B0\"", "video/mp4; codecs=\"hvc1.1.6.L93.B0\"",
      "video/webm; codecs=\"vp8\"", "video/webm; codecs=\"vp9\"",
      "video/mp4; codecs=\"av01.0.05M.08\"", "video/mp2t; codecs=\"avc1.42E01E\""
    ];
    var audioTypes = [
      "audio/mp4; codecs=\"mp4a.40.2\"", "audio/mpeg", "audio/ogg; codecs=\"vorbis\"",
      "audio/ogg; codecs=\"opus\"", "audio/webm; codecs=\"opus\"", "audio/wav; codecs=\"1\"",
      "audio/ac3", "audio/eac3"
    ];
    var videoResults = {};
    var audioResults = {};
    var mse = {};
    videoTypes.forEach(function (type) {
      try { videoResults[type] = video.canPlayType(type) || "no"; } catch (error) { videoResults[type] = "error"; }
      try { mse[type] = window.MediaSource && typeof MediaSource.isTypeSupported === "function" ?
        MediaSource.isTypeSupported(type) : "API not exposed"; } catch (error) { mse[type] = "error"; }
    });
    audioTypes.forEach(function (type) {
      try { audioResults[type] = audio.canPlayType(type) || "no"; } catch (error) { audioResults[type] = "error"; }
    });
    var recorder = {};
    ["video/webm;codecs=vp8,opus", "video/mp4;codecs=avc1.42E01E", "audio/webm;codecs=opus"].forEach(function (type) {
      try { recorder[type] = window.MediaRecorder && typeof MediaRecorder.isTypeSupported === "function" ?
        MediaRecorder.isTypeSupported(type) : "API not exposed"; } catch (error) { recorder[type] = "error"; }
    });
    return {
      videoCanPlayType: videoResults,
      audioCanPlayType: audioResults,
      mediaSourceExtensions: !!window.MediaSource,
      mseTypeSupport: mse,
      mediaRecorder: recorder,
      encryptedMediaExtensions: !!navigator.requestMediaKeySystemAccess
    };
  }

  function probeDrm() {
    var systems = ["com.microsoft.playready", "com.widevine.alpha", "org.w3.clearkey"];
    if (!navigator.requestMediaKeySystemAccess) return Promise.resolve({ api: "Not exposed", keySystems: {} });
    var checks = systems.map(function (system) {
      return navigator.requestMediaKeySystemAccess(system, [{
        initDataTypes: ["cenc"],
        videoCapabilities: [{ contentType: "video/mp4; codecs=\"avc1.42E01E\"" }]
      }]).then(function () {
        return [system, "Key-system configuration accepted"];
      }).catch(function (error) { return [system, (error && error.name) || "Not available"]; });
    });
    return Promise.all(checks).then(function (values) {
      var result = {};
      values.forEach(function (entry) { result[entry[0]] = entry[1]; });
      return { api: "Available", keySystems: result };
    });
  }

  function inspectWebApis() {
    var apiNames = [
      "Promise", "fetch", "XMLHttpRequest", "WebSocket", "EventSource", "WebAssembly",
      "SharedWorker", "ServiceWorker", "IndexedDB", "CacheStorage", "BroadcastChannel",
      "RTCPeerConnection", "MediaDevices", "MediaStream", "AudioContext", "OfflineAudioContext",
      "MediaRecorder", "MediaSource", "ResizeObserver", "IntersectionObserver",
      "MutationObserver", "PerformanceObserver", "OffscreenCanvas", "WebGLRenderingContext",
      "WebGL2RenderingContext", "requestAnimationFrame", "requestIdleCallback", "TextEncoder",
      "URLSearchParams", "Bluetooth", "USB", "Serial", "WebSocket"
    ];
    var values = {};
    apiNames.forEach(function (name) { values[name] = !!(window[name]); });
    values["CSS.supports"] = !!(window.CSS && typeof CSS.supports === "function");
    values["localStorage"] = false;
    values["sessionStorage"] = false;
    ["localStorage", "sessionStorage"].forEach(function (name) {
      try {
        var store = window[name], key = "__tvinfo_check__";
        store.setItem(key, "1");
        store.removeItem(key);
        values[name] = true;
      } catch (error) { values[name] = false; }
    });
    values["Fullscreen"] = !!(document.fullscreenEnabled || document.webkitFullscreenEnabled);
    values["PictureInPicture"] = !!document.pictureInPictureEnabled;
    values["MediaDevices.getUserMedia"] = !!((navigator.mediaDevices && navigator.mediaDevices.getUserMedia) ||
      navigator.getUserMedia || navigator.webkitGetUserMedia);
    values["Gamepad"] = !!(navigator.getGamepads || navigator.webkitGetGamepads);
    values["EncryptedMediaExtensions"] = !!navigator.requestMediaKeySystemAccess;
    values["WebRTC"] = !!(window.RTCPeerConnection || window.webkitRTCPeerConnection);
    values["WebAudio"] = !!(window.AudioContext || window.webkitAudioContext);
    values["Tizen"] = !!window.tizen;
    values["Samsung webapis"] = !!window.webapis;
    return values;
  }

  function collectProductInfo() {
    var info = {};
    var product = window.webapis && webapis.productinfo;
    var methods = ["getVersion", "getFirmware", "getModel", "getModelCode", "getRealModel",
      "getLocalSet", "getSmartTVServerType", "getSmartTVServerVersion",
      "isUHDAModel", "isUdPanelSupported", "is8KPanelSupported", "isOledPanelSupported", "isWallModel"];
    methods.forEach(function (method) {
      if (!product || typeof product[method] !== "function") info[method] = "Not exposed on this model/runtime";
      else info[method] = safeCall(product, method).value;
    });
    return info;
  }

  function collectNetworkInfo() {
    var network = window.webapis && webapis.network;
    var active = safeCall(network, "getActiveConnectionType").value;
    var map = { 0: "DISCONNECTED", 1: "WIFI", 2: "CELLULAR", 3: "ETHERNET" };
    return {
      browserOnline: navigator.onLine,
      activeConnectionType: has(active) ? (map[active] || String(active)) : "Not exposed",
      gatewayConnected: safeCall(network, "isConnectedToGateway").value,
      tvNetworkName: safeCall(network, "getTVName").value,
      navigatorConnection: clean(safeProperty(navigator, "connection"), 0),
      ipMacSsid: "Intentionally omitted from exported report"
    };
  }

  function collectTizenBasics() {
    return {
      platformVersion: getCapability("http://tizen.org/feature/platform.version"),
      platformName: getCapability("http://tizen.org/feature/platform.name"),
      deviceModel: getCapability("http://tizen.org/feature/device.model"),
      deviceManufacturer: getCapability("http://tizen.org/feature/device.manufacturer"),
      screenSizeFeature: getCapability("http://tizen.org/feature/screen.size.all"),
      openglEsFeature: getCapability("http://tizen.org/feature/graphics.opengl.es.version"),
      networkWifiFeature: getCapability("http://tizen.org/feature/network.wifi"),
      networkEthernetFeature: getCapability("http://tizen.org/feature/network.ethernet")
    };
  }

  function valueText(value) {
    if (value === undefined || value === null || value === "") return "Not exposed";
    if (typeof value === "string") return value;
    if (typeof value === "object") {
      try { return JSON.stringify(value, null, 2); } catch (error) { return "[unavailable]"; }
    }
    return String(value);
  }

  function addCard(container, title, object) {
    var card = document.createElement("article");
    card.className = "data-card";
    var heading = document.createElement("h3");
    heading.textContent = title;
    card.appendChild(heading);
    var rows = document.createElement("div");
    rows.className = "data-rows";
    Object.keys(object || {}).forEach(function (key) {
      var row = document.createElement("div"), label = document.createElement("div"), value = document.createElement("div");
      row.className = "data-row";
      label.className = "data-key";
      label.textContent = key;
      value.className = "data-value";
      value.textContent = valueText(object[key]);
      if (object[key] === true || object[key] === "OK" || object[key] === "Available") value.className += " value-good";
      else if (object[key] === false || value.textContent === "Not exposed") value.className += " value-warn";
      row.appendChild(label); row.appendChild(value); rows.appendChild(row);
    });
    card.appendChild(rows);
    container.appendChild(card);
  }

  function buildGroups() {
    var browser = report.browser || {}, tokens = browser.browserTokens || {}, engine = browser.engineAssessment || {};
    var tv = report.samsungProductInfo || {}, tizenInfo = report.tizen || {}, sys = report.systemProperties || {};
    var graphics = report.graphics || {}, media = report.media || {}, network = report.network || {};
    return {
      chromiumGrid: [
        ["Engine identification", {
          "Chromium / Chrome UA token": tokens.chromiumOrChromeVersion,
          "AppleWebKit UA token": tokens.appleWebKitVersion,
          "Edge token": tokens.edgeVersion,
          "SamsungBrowser token": tokens.samsungBrowserVersion,
          "Chromium token detected": engine.chromiumUserAgentTokenPresent,
          "Blink assessment": engine.blinkLikelyFromChromiumUserAgent ? "Likely Blink (UA signal only)" : "Not confirmed",
          "Blink exact version": engine.blinkExactVersion,
          "V8 family": engine.v8LikelyFamily,
          "V8 exact version": engine.v8ExactVersion,
          "Detection confidence": engine.confidence
        }],
        ["Browser runtime", browser.navigator || {}],
        ["User-Agent and Client Hints", { "User-Agent": (browser.navigator || {}).userAgent, "User-Agent Data": browser.clientHints }]
      ],
      tvGrid: [["Samsung ProductInfo", tv], ["Tizen platform capabilities", tizenInfo]],
      hardwareGrid: [
        ["CPU / system build", {
          "navigator.hardwareConcurrency": (browser.navigator || {}).hardwareConcurrency,
          "navigator.deviceMemory (GiB)": (browser.navigator || {}).deviceMemoryGiB,
          "Tizen CPU property": (sys.CPU || {}).value,
          "Tizen BUILD property": (sys.BUILD || {}).value
        }],
        ["Memory", { "Tizen MEMORY property": (sys.MEMORY || {}).value, "JavaScript performance.memory": report.performanceMemory || "Not exposed" }],
        ["Storage", { "Tizen STORAGE property": (sys.STORAGE || {}).value, "Storage estimate API": report.storageEstimate || "Not exposed" }],
        ["Display", {
          "Screen width": screen.width, "Screen height": screen.height,
          "Available width": screen.availWidth, "Available height": screen.availHeight,
          "Device pixel ratio": window.devicePixelRatio,
          "Tizen DISPLAY property": (sys.DISPLAY || {}).value, "Tizen PANEL property": (sys.PANEL || {}).value
        }]
      ],
      graphicsGrid: [["WebGL / GPU", graphics], ["Tizen source and panel properties", {
        "SOURCE_INFO": (sys.SOURCE_INFO || {}).value, "PANEL": (sys.PANEL || {}).value
      }]],
      networkGrid: [["Network status", network], ["Tizen network properties", {
        "NETWORK": (sys.NETWORK || {}).value, "WIFI_NETWORK": (sys.WIFI_NETWORK || {}).value,
        "ETHERNET_NETWORK": (sys.ETHERNET_NETWORK || {}).value
      }]],
      webGrid: [["Web API availability", report.webApis || {}], ["Tizen runtime", {
        "tizen object": !!window.tizen, "tizen.systeminfo": !!(window.tizen && tizen.systeminfo),
        "tizen.application": !!(window.tizen && tizen.application), "Samsung webapis": !!window.webapis,
        "Samsung ProductInfo": !!(window.webapis && webapis.productinfo),
        "Samsung Network API": !!(window.webapis && webapis.network)
      }]],
      mediaGrid: [
        ["Audio / video formats", { "video.canPlayType": media.videoCanPlayType, "audio.canPlayType": media.audioCanPlayType }],
        ["Streaming / recording / DRM", {
          "MediaSource Extensions": media.mediaSourceExtensions, "MSE type support": media.mseTypeSupport,
          "MediaRecorder support": media.mediaRecorder, "DRM key systems": report.drm
        }]
      ]
    };
  }

  function render() {
    var groups = buildGroups();
    Object.keys(groups).forEach(function (id) {
      var container = document.getElementById(id);
      if (!container) return;
      container.innerHTML = "";
      groups[id].forEach(function (card) { addCard(container, card[0], card[1]); });
    });
    var product = report.samsungProductInfo || {}, model = product.getModel, realModel = product.getRealModel;
    var chrome = (report.browser && report.browser.browserTokens &&
      report.browser.browserTokens.chromiumOrChromeVersion) || "Not detected";
    var tizenVersion = (report.tizen && report.tizen.platformVersion && report.tizen.platformVersion.value) || "Tizen version not exposed";
    document.getElementById("deviceTitle").textContent =
      has(realModel) && realModel !== "Not exposed on this model/runtime" ? realModel :
      (has(model) && model !== "Not exposed on this model/runtime" ? model : "Samsung Smart TV");
    document.getElementById("deviceSubtitle").textContent =
      "Device profile detected from live TV APIs. Values are grouped by source and availability.";
    document.getElementById("heroPlatform").textContent = String(tizenVersion);
    document.getElementById("heroChromium").textContent = chrome;
    document.getElementById("heroDisplay").textContent = screen.width + " × " + screen.height;
    document.getElementById("chromiumVersion").textContent = chrome;
    document.getElementById("engineTitle").textContent =
      chrome !== "Not present in User-Agent" && chrome !== "Not detected" ?
      "Chromium-based browser signal detected" : "Chromium token not detected";
    document.getElementById("engineDescription").textContent =
      "This version comes from the TV's current User-Agent. This WGT does not bundle or upgrade Chromium.";
    document.getElementById("engineConfidence").textContent =
      (report.browser && report.browser.engineAssessment && report.browser.engineAssessment.confidence) || "—";
    document.getElementById("scanTime").textContent = "Scanned " + new Date(report.metadata.collectedAt).toLocaleString();
    document.getElementById("scanStatus").className = "status-pill ready";
    document.getElementById("scanStatus").innerHTML = "<i></i> SCAN COMPLETE";
    document.getElementById("rawReport").textContent = JSON.stringify(report, null, 2);
  }

  function toast(message) {
    var element = document.getElementById("toast");
    element.textContent = message;
    element.className = "toast show";
    setTimeout(function () { element.className = "toast"; }, 2200);
  }

  function showSection(id) {
    Array.prototype.forEach.call(document.querySelectorAll(".content-section"), function (item) {
      item.classList.toggle("visible", item.id === id);
    });
    Array.prototype.forEach.call(document.querySelectorAll(".nav-tab"), function (item) {
      item.classList.toggle("active", item.getAttribute("data-target") === id);
    });
  }

  function collectStorageEstimate() {
    try {
      if (navigator.storage && typeof navigator.storage.estimate === "function") {
        return navigator.storage.estimate().then(function (value) { return clean(value, 0); })
          .catch(function () { return "Not available"; });
      }
    } catch (error) {}
    return Promise.resolve("Not exposed");
  }

  function collectClientHints() {
    try {
      if (navigator.userAgentData && typeof navigator.userAgentData.getHighEntropyValues === "function") {
        return navigator.userAgentData.getHighEntropyValues([
          "architecture", "bitness", "formFactors", "fullVersionList", "model",
          "platform", "platformVersion", "wow64"
        ]).then(function (value) { return clean(value, 0); })
          .catch(function (error) { return { status: (error && error.name) || "Client Hints unavailable" }; });
      }
    } catch (error) {}
    return Promise.resolve("User-Agent Client Hints API not exposed");
  }

  function scan() {
    scanStarted = Date.now();
    document.getElementById("scanStatus").className = "status-pill";
    document.getElementById("scanStatus").innerHTML = "<i></i> SCANNING";
    document.getElementById("scanTime").textContent = "Collecting TV APIs…";
    report = {
      metadata: {
        app: "TV Info Lab", reportVersion: "1.0.0", collectedAt: new Date().toISOString(),
        note: "Only values exposed to this WGT are collected. Private identifiers and network addresses are redacted."
      },
      browser: inspectBrowser(), tizen: collectTizenBasics(),
      samsungProductInfo: collectProductInfo(), network: collectNetworkInfo(),
      graphics: inspectGraphics(), webApis: inspectWebApis(), media: inspectMedia(),
      performanceMemory: safeProperty(performance, "memory"), userAgent: navigator.userAgent
    };
    Promise.all([
      getSystemProperty("BUILD"), getSystemProperty("CPU"), getSystemProperty("DISPLAY"),
      getSystemProperty("MEMORY"), getSystemProperty("STORAGE"), getSystemProperty("NETWORK"),
      getSystemProperty("WIFI_NETWORK"), getSystemProperty("ETHERNET_NETWORK"),
      getSystemProperty("PANEL"), getSystemProperty("SOURCE_INFO"),
      collectStorageEstimate(), collectClientHints(), probeDrm()
    ]).then(function (values) {
      report.systemProperties = {
        BUILD: values[0], CPU: values[1], DISPLAY: values[2], MEMORY: values[3], STORAGE: values[4],
        NETWORK: values[5], WIFI_NETWORK: values[6], ETHERNET_NETWORK: values[7],
        PANEL: values[8], SOURCE_INFO: values[9]
      };
      report.storageEstimate = values[10];
      report.browser.clientHints = values[11];
      report.drm = values[12];
      report.metadata.scanDurationMs = Date.now() - scanStarted;
      render();
    }).catch(function (error) {
      report.metadata.scanError = error.name || "Unknown scan error";
      render();
    });
  }

  function fallbackCopy(text) {
    try {
      var input = document.createElement("textarea");
      input.value = text;
      input.style.position = "fixed";
      input.style.left = "-9999px";
      document.body.appendChild(input);
      input.select();
      var ok = document.execCommand("copy");
      document.body.removeChild(input);
      toast(ok ? "Report copied" : "Copy unavailable — use Export JSON");
    } catch (error) { toast("Copy unavailable — use Export JSON"); }
  }

  function copyReport() {
    var text = JSON.stringify(report, null, 2);
    if (navigator.clipboard && navigator.clipboard.writeText) {
      navigator.clipboard.writeText(text).then(function () { toast("Diagnostic report copied"); })
        .catch(function () { fallbackCopy(text); });
    } else fallbackCopy(text);
  }

  function downloadReport() {
    try {
      var blob = new Blob([JSON.stringify(report, null, 2)], { type: "application/json" });
      var url = URL.createObjectURL(blob);
      var link = document.createElement("a");
      link.href = url;
      link.download = "samsung-tv-diagnostics.json";
      document.body.appendChild(link);
      link.click();
      document.body.removeChild(link);
      setTimeout(function () { URL.revokeObjectURL(url); }, 1500);
      toast("JSON export requested");
    } catch (error) { toast("Export failed on this runtime"); }
  }

  document.addEventListener("DOMContentLoaded", function () {
    document.getElementById("refreshBtn").addEventListener("click", scan);
    document.getElementById("copyBtn").addEventListener("click", copyReport);
    document.getElementById("downloadBtn").addEventListener("click", downloadReport);
    Array.prototype.forEach.call(document.querySelectorAll(".nav-tab"), function (button) {
      button.addEventListener("click", function () { showSection(button.getAttribute("data-target")); });
    });
    document.addEventListener("keydown", function (event) {
      if (event.key === "Escape" || event.keyCode === 10009) showSection("chromiumSection");
    });
    scan();
  });
}());
