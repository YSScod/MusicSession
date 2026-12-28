const slidesData = {
  s60: [
    { src: "./assets/game_title_screen.png", caption: "Title Screen (S60 / N-Gage) — Press 5 to Start" },
    { src: "./assets/main_menu_screen.png", caption: "Main Menu & Track Selection" },
    { src: "./assets/gameplay_screen.png", caption: "3-Lane Note Highway — Live Gameplay" }
  ],
  s80: [
    { src: "./assets/s80_gameplay.gif", caption: "Nokia 9300i Communicator (640×200) — Widescreen Gameplay" },
    { src: "./assets/game_title_screen.png", caption: "Series 80 Edition — Wide Fret Layout Preview" }
  ]
};

let currentPlatform = "s60";
let currentIndex = 0;

function activatePlatform(platform) {
  currentPlatform = platform;
  currentIndex = 0;

  const body = document.body;
  const frame = document.getElementById("device-frame");
  const title = document.getElementById("device-title");
  const themeLabel = document.getElementById("current-theme-label");

  if (platform === "s80") {
    body.classList.add("theme-s80");
    frame.classList.remove("ngage-mode");
    frame.classList.add("s80-mode");
    title.textContent = "LIVE VIEW // NOKIA 9300i COMMUNICATOR (640×200)";
    themeLabel.textContent = "EDITION: SERIES 80 COMMUNICATOR";

    document.getElementById("tab-s80").classList.add("active-platform");
    document.getElementById("tab-s60").classList.remove("active-platform");
    document.getElementById("card-s80").classList.add("highlighted");
    document.getElementById("card-s60").classList.remove("highlighted");
  } else {
    body.classList.remove("theme-s80");
    frame.classList.remove("s80-mode");
    frame.classList.add("ngage-mode");
    title.textContent = "LIVE VIEW // NOKIA N-GAGE QD (176×208)";
    themeLabel.textContent = "EDITION: SERIES 60 / N-GAGE";

    document.getElementById("tab-s60").classList.add("active-platform");
    document.getElementById("tab-s80").classList.remove("active-platform");
    document.getElementById("card-s60").classList.add("highlighted");
    document.getElementById("card-s80").classList.remove("highlighted");
  }

  renderSlide();
}

function renderSlide() {
  const list = slidesData[currentPlatform];
  const item = list[currentIndex];
  document.getElementById("live-screen-img").src = item.src;
  document.getElementById("slide-caption").textContent = item.caption;
  document.getElementById("slide-counter").textContent = (currentIndex + 1) + " / " + list.length;
}

function nextSlide() {
  const list = slidesData[currentPlatform];
  currentIndex = (currentIndex + 1) % list.length;
  renderSlide();
}

function prevSlide() {
  const list = slidesData[currentPlatform];
  currentIndex = (currentIndex - 1 + list.length) % list.length;
  renderSlide();
}