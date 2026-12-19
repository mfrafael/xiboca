# Performance on the console

A menu that drops frames feels broken however good it looks. The looks
are built to hold 60 frames per second, and the tour measures it (see [CONSOLE_VALIDATION.md](CONSOLE_VALIDATION.md)). This page
says what keeps a UI fast on PS5 through ps5-opengl, and what was measured.

## Where the time goes

A UI frame has three costs:

1. **Recording** (CPU): the design computes rectangles and appends instances.
   A screen is a few hundred to a few thousand 96-byte instances; this takes
   well under a millisecond.
2. **Submitting** (CPU, driver): one buffer upload and one draw call per run.
   This is the cost to watch: each draw call has a fixed price in the driver.
3. **Shading** (GPU): every instance is a quad whose fragment shader evaluates
   one small signed distance function. A full-screen
   picture shades every pixel of the screen once.

## Rules that keep it fast

**Keep runs long.** A run is a stretch of instances that share a clip
rectangle and a texture; each run is one draw call.

- Text does not break a run: the font atlases sit on texture units of their
  own (`GlBatch::create_font_texture` returns a slot handle).
- An *image* starts a run and the next image with another texture starts
  another. Draw images of the same texture together; a grid of 24 different
  covers is 24 runs, which is fine.
- A clip rectangle starts a run. Clip a region (a scrolling list), not each
  row.
- `polygon` uses a second program and always starts a run. Prefer the SDF
  shapes (`triangle` with an angle, `arc`, `line`); they are also the only
  ones with anti-aliased edges.

**One mip level per texture.** Textures with mip chains leave ps5-opengl's
fast path. Every texture the kit creates sets `GL_TEXTURE_MAX_LEVEL` to 0.

**Orphan the instance buffer.** The batch re-specifies its buffer storage
before filling it each frame (`glBufferData(..., nullptr)` then
`glBufferSubData`). Reusing the same storage makes the driver wait for the
GPU to finish reading the previous frame.

**Never read the display surface back.** `glReadPixels` from framebuffer 0 is
a slow CPU path. The tour's pictures are drawn a second time into a small
off-screen target and read from there.

**Do nothing slow on the frame.** No file reads, no decoding, no shader
compilation after start-up. Fonts are baked offline; sounds are decoded at launch.

**Allocate at start-up.** `DrawList` keeps its vectors between frames, so
recording allocates nothing once the lists have grown. Avoid building many
`std::string`s per frame; format numbers with `snprintf` into a stack buffer.

**Frame time, not frame count.** Animation advances by measured time, clamped
to 50 ms, so a hitch (a system notification, a screenshot) costs one late
frame and no visible jump.

## Start-up

Start-up is not free, and it is paid again every time an app closes its
display and opens it again. Measured in ProsperoLight's launcher (four
programs, four fonts, twenty sounds, 3840 x 2160) on 2026-10-02:

| Step | Time after the launcher began to open |
| --- | --- |
| Display open (EGL, 4K surface) | 0.36 s |
| `Renderer::init`: the four programs | 3.6 s (each about 0.5 s, whatever its size) |
| Four fonts read and uploaded | 3.9 s |
| Sounds, controller, the screens built | 4.0 s |
| First frame presented | 5.8 s (the first `present` alone took 1.75 s) |

The log says how long each program took (`[HUI] program batch2d built in 561
ms`). Drawing every screen once before the first frame did not help: the
first draw costs the same whatever it draws (1.74 s, then 2 to 4 ms for each
further screen). The OpenGL runtime's shader cache did not shorten any of it.
These numbers were taken with an unbuffered log on `/data`, where every line
the runtime prints while compiling costs tens of milliseconds, so part of
each step is log writing; how much is not yet measured.

What follows from it:

- **Keep the splash picture until the first frame.** The OpenGL runtime hides
  it when the display opens, which leaves the screen black for all of the
  above. The build links with `--wrap=sceSystemServiceHideSplashScreen`,
  `src/runtime/runtime_shims.c` holds the request back, and
  `sys::hide_splash_screen()` (called after the first swap) lets it through.
- **Do not close the display for something short.** Reopening costs the whole
  table again.

## Budget

A 60 Hz frame is 16.67 ms. The app's log prints frame statistics every 600
frames (`[HUI] frames=600 avg=... p99=... max=... draws=... shapes=...`).

As a guide for a 4K UI on this renderer:

| Quantity | Comfortable | Look again |
| --- | --- | --- |
| Draw calls per frame | under 60 | over 150 |
| Instances per frame | under 6,000 | over 20,000 |
| Texture uploads per frame | 0 | any |
