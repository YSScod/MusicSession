(function () {
  "use strict";

  // 1. Navigation Tabs + Anchor Link Support
  const navTabs = document.querySelectorAll(".nav-tab");
  const tabPanels = document.querySelectorAll(".tab-panel");

  function activateTab(tabId, updateHash) {
    const validIds = Array.from(tabPanels).map((p) => p.getAttribute("data-panel"));
    const targetId = validIds.includes(tabId) ? tabId : "about";

    navTabs.forEach((tab) => {
      tab.classList.toggle("active", tab.getAttribute("data-tab") === targetId);
    });

    tabPanels.forEach((panel) => {
      panel.classList.toggle("active", panel.getAttribute("data-panel") === targetId);
    });

    if (updateHash) {
      history.replaceState(null, "", "#" + targetId);
    }
  }

  navTabs.forEach((tab) => {
    tab.addEventListener("click", function (e) {
      e.preventDefault();
      activateTab(this.getAttribute("data-tab"), true);
    });
  });

  const btnQuickDownload = document.getElementById("btnQuickDownload");
  if (btnQuickDownload) {
    btnQuickDownload.addEventListener("click", function (e) {
      e.preventDefault();
      activateTab("download", true);
      window.scrollTo({ top: 0, behavior: "smooth" });
    });
  }

  function syncFromHash() {
    const hash = window.location.hash.replace("#", "").toLowerCase();
    if (hash) {
      activateTab(hash, false);
    }
  }
  window.addEventListener("hashchange", syncFromHash);
  syncFromHash();

  // 2. Download Tab: Hardware vs. Emulator Install Mini-Tabs
  const installTabBtns = document.querySelectorAll(".install-tab-btn");
  const installPanels = document.querySelectorAll(".install-panel");

  installTabBtns.forEach((btn) => {
    btn.addEventListener("click", function () {
      const target = this.getAttribute("data-install");
      installTabBtns.forEach((b) => b.classList.toggle("active", b === this));
      installPanels.forEach((p) => {
        p.classList.toggle("active", p.getAttribute("data-install-panel") === target);
      });
    });
  });

  // 3. Persistent N-Gage QD Screenshot Viewer (Actual ./assets/ filenames)
  const screenshots = [
    { src: "assets/game_title_screen.png", caption: "Title Screen — Press 5 to Start" },
    { src: "assets/main_menu_screen.png", caption: "Main Menu — Native Symbian S60 UI" },
    { src: "assets/gameplay_screen.png", caption: "Live Gameplay — Note Highway @ 60 FPS" },
    { src: "assets/score_screen.png", caption: "Score Screen — PERFECT / GOOD Breakdown" },
    { src: "assets/settings_screen.png", caption: "Settings — Audio Offset Calibration" },
    { src: "assets/about_screen.png", caption: "About Screen — Build Info & Credits" },
    { src: "assets/game%20icon_screen.png", caption: "S60 App Launcher — Music Session Icon" }
  ];

  let currentIndex = 0;
  let isZoom2x = false;

  const screenImage = document.getElementById("screenImage");
  const screenCounter = document.getElementById("screenCounter");
  const screenCaption = document.getElementById("screenCaption");
  const btnPrev = document.getElementById("btnPrev");
  const btnNext = document.getElementById("btnNext");

  const btnZoomToggle = document.getElementById("btnZoomToggle");
  const zoomStateLabel = document.getElementById("zoomStateLabel");
  const zoomModal = document.getElementById("zoomModal");
  const zoomModalImage = document.getElementById("zoomModalImage");
  const zoomModalCaption = document.getElementById("zoomModalCaption");
  const btnZoomClose = document.getElementById("btnZoomClose");
  const btnModalPrev = document.getElementById("btnModalPrev");
  const btnModalNext = document.getElementById("btnModalNext");

  function renderScreenshot() {
    const item = screenshots[currentIndex];
    screenImage.src = item.src;
    screenImage.alt = item.caption;
    screenCounter.textContent = (currentIndex + 1) + " / " + screenshots.length;
    screenCaption.textContent = item.caption;

    zoomModalImage.src = item.src;
    zoomModalImage.alt = item.caption;
    zoomModalCaption.textContent = item.caption;
  }

  function prevScreenshot() {
    currentIndex = (currentIndex - 1 + screenshots.length) % screenshots.length;
    renderScreenshot();
  }

  function nextScreenshot() {
    currentIndex = (currentIndex + 1) % screenshots.length;
    renderScreenshot();
  }

  function setZoom(zoomed) {
    isZoom2x = zoomed;
    zoomStateLabel.textContent = isZoom2x ? "2x" : "1x";
    btnZoomToggle.classList.toggle("active", isZoom2x);
    btnZoomToggle.setAttribute("aria-pressed", String(isZoom2x));
    zoomModal.classList.toggle("open", isZoom2x);
    zoomModal.setAttribute("aria-hidden", String(!isZoom2x));
  }

  btnPrev.addEventListener("click", prevScreenshot);
  btnNext.addEventListener("click", nextScreenshot);
  btnModalPrev.addEventListener("click", prevScreenshot);
  btnModalNext.addEventListener("click", nextScreenshot);

  btnZoomToggle.addEventListener("click", function () {
    setZoom(!isZoom2x);
  });

  btnZoomClose.addEventListener("click", function () {
    setZoom(false);
  });

  zoomModal.addEventListener("click", function (e) {
    if (e.target === zoomModal) {
      setZoom(false);
    }
  });

  document.addEventListener("keydown", function (e) {
    if (e.key === "Escape" && isZoom2x) {
      setZoom(false);
    }
  });

  renderScreenshot();
})();
