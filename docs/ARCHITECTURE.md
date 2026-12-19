# Architecture

Xiboca is ORION Media Center's engine with four looks of its own on top. It
is immediate mode: every frame, a screen computes rectangles and records
shapes; one OpenGL program draws them. There is no widget tree, no layout
engine and no scripting layer.

## Layers

```mermaid
flowchart TB
    subgraph app["The app"]
        main["src/main.cpp<br/>frame loop"]
        shell["app/shell<br/>runs the look in use, switches them"]
        tour["app/tour<br/>scripted input, pictures, statistics"]
        concepts["concepts/*.cpp<br/>one file per look"]
        looks["looks/<br/>More, Settings, Help, search, covers, network"]
        xui["xui/<br/>the Xbox 360's own scenes"]
        library["library/, orion/<br/>titles, emulators, shares, starting games"]
    end
    subgraph kit["The engine"]
        ui["ui/<br/>fonts, glyphs, motion"]
        gfx["gfx/<br/>draw list, batch, renderer"]
        audio["audio/<br/>mixer, cues, sound bank, music"]
        core["core/<br/>input, springs, settings, save files"]
    end
    subgraph platform["Platform"]
        ps5["platform/ps5<br/>EGL display, pad, audio out, system"]
        host["host/<br/>PC renderer for pictures"]
    end
    main --> shell --> concepts
    main --> tour --> shell
    concepts --> looks --> library
    concepts --> xui
    looks --> xui --> gfx
    concepts --> ui --> gfx
    concepts --> audio
    concepts --> core
    main --> ps5
    host --> shell
    gfx --> gl["OpenGL 4.6 (ps5-opengl on the console, Mesa on the PC)"]
```

Nothing above the platform layer knows which machine it runs on. The same
shell, designs and tour run on the console and, through `host/`, on a PC with
Mesa's software renderer. That is what makes fast iteration and unit tests
possible.

## One frame

```mermaid
sequenceDiagram
    participant M as main loop
    participant P as pad
    participant S as shell
    participant D as active design
    participant R as renderer
    participant A as mixer (audio thread)
    M->>P: read every buffered sample
    M->>S: update(input, dt)
    S->>D: update(input, dt, feedback)
    D-->>S: cues, rumble
    M->>A: play the cues in the design's sound set
    M->>S: compose(renderer)
    S->>D: draw(frame)
    D-->>S: ground colour, scene list, overlay list
    S->>R: ground, scene, overlay
    M->>R: present(framebuffer 0)
    M->>M: swap (vsync paces the loop)
```

- **Update** owns all state and all animation: springs advance by `dt`,
  which is measured frame start to frame start and clamped so a hitch cannot
  teleport anything.
- **Draw** is pure. A design reads its state and fills a `Frame`. The shell
  may call it more than once per frame (both designs are drawn during a
  switch).
- **Present** uploads the frame's instances once and issues one instanced
  draw per *run*: a stretch of shapes that share a clip rectangle and a
  texture. A typical screen is 2 to 15 draw calls.

## Rendering

| Piece | What it does |
| --- | --- |
| `gfx::DrawList` | Records instances (96 bytes each: rectangle, two colours, border colour, parameters) and applies clip, transform and opacity on the CPU as they are recorded |
| `gfx::GlBatch` | One vertex and fragment shader pair draws every instance as a quad; the fragment shader evaluates a signed distance function per shape, so edges are anti-aliased at any scale without multisampling |
| `gfx::Font` | Signed-distance-field atlases baked offline (`tools/bake-fonts.sh`), one single-channel texture per face, bound to fixed texture units so text never breaks a run |
| `gfx::Renderer` | Plays a frame's lists in order |
| `gfx::Canvas` | An off-screen render target |

Everything on screen, in every look, goes through these
classes and therefore through OpenGL. There is no second renderer, no CPU
rasteriser and no system UI in the picture.

## Sound

The mixer runs on its own thread (48 kHz, stereo, 32 voices, three buses, a
soft limiter). The game thread posts commands through a lock-free queue;
posting never blocks or allocates. Music is decoded on the main thread into a
ring buffer about 0.7 seconds ahead.

## Input

`platform/ps5/pad` reads every sample the controller buffered since the last
frame. `core/input` folds them into one `InputFrame`: press edges are
accumulated across samples (a tap shorter than a frame still registers),
directions repeat while held, sticks get a radial dead zone, and a controller
that disconnects or is taken by the system overlay releases everything.

## Files

The map of the repository is in [AGENTS.md](../AGENTS.md).
