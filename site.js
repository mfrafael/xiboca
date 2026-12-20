// Xiboca's page: the screen in the middle of the strip dresses the page.
const looks = ["blades", "nxe", "kinect", "metro"];
const strip = document.querySelector(".strip");
const screens = [...strip.children];
const buttons = document.querySelectorAll("[data-to]");
const still = matchMedia("(prefers-reduced-motion: reduce)");
let current = 0;

function centre(screen) {
  return screen.offsetLeft - strip.offsetLeft + screen.offsetWidth / 2;
}

function dress(index) {
  if (index === current) return;
  current = index;
  document.documentElement.dataset.look = looks[index];
  document.querySelector(".play").hash = looks[index]; // the demo starts on it
  for (const button of buttons) button.setAttribute("aria-pressed", button.dataset.to === looks[index]);
}

function show(index) {
  const screen = screens[index];
  if (!screen) return;
  strip.scrollTo({ left: centre(screen) - strip.clientWidth / 2, behavior: still.matches ? "auto" : "smooth" });
}

strip.addEventListener("scroll", () => {
  const middle = strip.scrollLeft + strip.clientWidth / 2;
  const away = screens.map((screen) => Math.abs(centre(screen) - middle));
  dress(away.indexOf(Math.min(...away)));
}, { passive: true });

strip.addEventListener("keydown", (event) => {
  const step = { ArrowLeft: -1, ArrowRight: 1 }[event.key];
  if (!step) return;
  event.preventDefault();
  show(current + step);
});

screens.forEach((screen, index) => screen.addEventListener("click", () => show(index)));
for (const button of buttons) button.addEventListener("click", () => show(looks.indexOf(button.dataset.to)));

// A finger already drags the strip; this lets a mouse do it too.
let drag = null;
let dragged = false;

strip.addEventListener("pointerdown", (event) => {
  dragged = false;
  if (event.pointerType !== "mouse" || event.button !== 0) return;
  drag = { x: event.clientX, left: strip.scrollLeft, from: current };
});

strip.addEventListener("pointermove", (event) => {
  if (!drag) return;
  const moved = event.clientX - drag.x;
  if (!dragged && Math.abs(moved) < 6) return;
  if (!dragged) {
    dragged = true;
    strip.setPointerCapture(event.pointerId);
    strip.classList.add("dragging");
  }
  strip.scrollLeft = drag.left - moved;
});

function release(event) {
  if (!drag) return;
  const { x, from } = drag;
  drag = null;
  if (!dragged) return;
  // A short flick is enough to reach the next screen.
  const moved = event.clientX - x;
  const next = current === from && Math.abs(moved) > 50 ? from - Math.sign(moved) : current;
  show(Math.max(0, Math.min(screens.length - 1, next)));
  // Snapping comes back once the strip is at rest, or it would jump there.
  setTimeout(() => { if (!drag) strip.classList.remove("dragging"); }, still.matches ? 0 : 800);
}
strip.addEventListener("pointerup", release);
strip.addEventListener("pointercancel", release);

// The end of a drag is not a click on the screen under it.
strip.addEventListener("click", (event) => {
  if (dragged) event.stopPropagation();
  dragged = false;
}, true);

// The pictures of More and Settings can be swiped as well.
for (const stack of document.querySelectorAll(".stack")) {
  let start = null;
  stack.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    start = event.clientX;
    stack.setPointerCapture(event.pointerId);
  });
  stack.addEventListener("pointerup", (event) => {
    if (start === null) return;
    const moved = event.clientX - start;
    start = null;
    if (Math.abs(moved) > 40) show(current - Math.sign(moved));
  });
  stack.addEventListener("pointercancel", () => { start = null; });
}

for (const image of document.querySelectorAll(".strip img, .stack img")) image.draggable = false;

// The demo opens over the page, full screen. Leaving the full screen (Esc) closes it.
let demo = null;

function closeDemo() {
  if (!demo) return;
  demo.remove();
  demo = null;
  if (document.fullscreenElement) document.exitFullscreen();
  if (history.state === "demo") history.back();
  document.querySelector(".play").focus();
}

document.querySelector(".play").addEventListener("click", (event) => {
  if (event.ctrlKey || event.metaKey || event.shiftKey) return;
  event.preventDefault();
  demo = document.createElement("iframe");
  demo.className = "demo";
  demo.title = "Xiboca demo";
  demo.allow = "autoplay; fullscreen; gamepad";
  demo.src = event.currentTarget.href;
  demo.onload = () => demo?.contentWindow.focus();
  document.body.append(demo);
  history.pushState("demo", "");
  // Sideways on a phone, where it can be asked for. Refused, it still fills the window.
  demo.requestFullscreen?.().then(() => screen.orientation.lock?.("landscape")).catch(() => {});
});
document.addEventListener("fullscreenchange", () => { if (!document.fullscreenElement) closeDemo(); });
addEventListener("popstate", closeDemo);
addEventListener("message", (event) => { if (event.origin === location.origin && event.data === "close-demo") closeDemo(); });
