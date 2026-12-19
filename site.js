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
