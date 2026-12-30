<script setup>
import { computed, onBeforeUnmount, ref, watch } from 'vue'
import { apiFetch } from '../../../fetch_utils'
import { CORNER_KEYS, isUsableQuad, moveCorners, perspective, pictureCorners } from '../../../projector_geometry'

const props = defineProps({
  platform: String,
  config: Object,
})
const config = ref(props.config)

const num = (key, fallback) => {
  const value = Number(config.value[key])
  return Number.isFinite(value) ? value : fallback
}

// Preview geometry, in a 1600x900 drawing
const FRAME_WIDTH = 1600
const FRAME_HEIGHT = 900
const CORNER_NAMES = ['tl', 'tr', 'br', 'bl']
const frame = ref(null)
const activeCorner = ref(null)
let drag = null

const baseCorners = computed(() => pictureCorners({
  left: num('projector_margin_left', 0),
  right: num('projector_margin_right', 0),
  top: num('projector_margin_top', 0),
  bottom: num('projector_margin_bottom', 0),
}))
const cornerOffsets = computed(() => CORNER_KEYS.map(key => num(key, 0)))
const movedCorners = computed(() => moveCorners(baseCorners.value, cornerOffsets.value))
const cornersUsable = computed(() => isUsableQuad(movedCorners.value))
// The stream ignores unusable corners, so the preview does too
const corners = computed(() => cornersUsable.value ? movedCorners.value : baseCorners.value)

const toPoint = ({ x, y }) => `${(x * FRAME_WIDTH).toFixed(1)},${(y * FRAME_HEIGHT).toFixed(1)}`
const outline = computed(() => corners.value.map(toPoint).join(' '))
const baseOutline = computed(() => baseCorners.value.map(toPoint).join(' '))
const gridLines = computed(() => {
  const map = perspective(corners.value)
  const lines = []
  for (let i = 1; i < 8; ++i) lines.push([map(i / 8, 0), map(i / 8, 1)])
  for (let i = 1; i < 6; ++i) lines.push([map(0, i / 6), map(1, i / 6)])
  return lines.map(line => line.map(toPoint).join(' '))
})
const pictureFilter = computed(() => {
  const brightness = 1 + num('projector_brightness', 0) / 200
  const contrast = num('projector_contrast', 100) / 100
  const saturation = num('projector_saturation', 100) / 100
  return `brightness(${brightness}) contrast(${contrast}) saturate(${saturation})`
})

/**
 * Store new corner positions unless they would fold the picture over itself.
 */
const setCorners = (positions) => {
  const offsets = positions.flatMap(({ x, y }, i) => [
    Math.round((Math.min(1, Math.max(0, x)) - baseCorners.value[i].x) * 1000),
    Math.round((Math.min(1, Math.max(0, y)) - baseCorners.value[i].y) * 1000),
  ].map(offset => offset || 0))  // avoid -0, which would not count as the default
  if (!isUsableQuad(moveCorners(baseCorners.value, offsets))) return
  CORNER_KEYS.forEach((key, i) => { config.value[key] = offsets[i] })
}

const pointerPosition = (event) => {
  const box = frame.value.getBoundingClientRect()
  return { x: (event.clientX - box.left) / box.width, y: (event.clientY - box.top) / box.height }
}

/**
 * Start dragging one corner, or the whole picture when `corner` is null.
 */
const startDrag = (event, corner) => {
  activeCorner.value = corner
  drag = { corner, from: pointerPosition(event), start: corners.value.map(c => ({ ...c })) }
  frame.value.setPointerCapture?.(event.pointerId)
}

const moveDrag = (event) => {
  if (!drag) return
  const { x, y } = pointerPosition(event)
  let dx = x - drag.from.x
  let dy = y - drag.from.y
  if (drag.corner === null) {
    // Stop the whole picture at the frame edges instead of squashing it
    dx = Math.min(Math.max(dx, -Math.min(...drag.start.map(c => c.x))), 1 - Math.max(...drag.start.map(c => c.x)))
    dy = Math.min(Math.max(dy, -Math.min(...drag.start.map(c => c.y))), 1 - Math.max(...drag.start.map(c => c.y)))
  }
  setCorners(drag.start.map((c, i) => (drag.corner === null || drag.corner === i) ? { x: c.x + dx, y: c.y + dy } : c))
}

const endDrag = () => { drag = null }

const nudgeCorner = (event, corner) => {
  const step = (event.shiftKey ? 10 : 1) / 1000
  const move = { ArrowLeft: [-step, 0], ArrowRight: [step, 0], ArrowUp: [0, -step], ArrowDown: [0, step] }[event.key]
  if (!move) return
  event.preventDefault()
  setCorners(corners.value.map((c, i) => i === corner ? { x: c.x + move[0], y: c.y + move[1] } : c))
}

const resetCorners = () => CORNER_KEYS.forEach((key) => { config.value[key] = 0 })

const reset = () => {
  config.value.projector_margin_left = 0
  config.value.projector_margin_right = 0
  config.value.projector_margin_top = 0
  config.value.projector_margin_bottom = 0
  config.value.projector_brightness = 0
  config.value.projector_contrast = 100
  config.value.projector_saturation = 100
  resetCorners()
}

const CODE_PREFIX = 'SPJ2:'
const OLD_CODE_PREFIX = 'SPJ1:'  // codes from before the corners existed
const OLD_CODE_LENGTH = 7
const KEYS = [
  'projector_margin_left',
  'projector_margin_right',
  'projector_margin_top',
  'projector_margin_bottom',
  'projector_brightness',
  'projector_contrast',
  'projector_saturation',
  ...CORNER_KEYS,
]
const RANGES = {
  projector_margin_left: [0, 45],
  projector_margin_right: [0, 45],
  projector_margin_top: [0, 45],
  projector_margin_bottom: [0, 45],
  projector_brightness: [-100, 100],
  projector_contrast: [0, 200],
  projector_saturation: [0, 200],
  ...Object.fromEntries(CORNER_KEYS.map(key => [key, [-1000, 1000]])),
}
const DEFAULTS = [0, 0, 0, 0, 0, 100, 100, ...CORNER_KEYS.map(() => 0)]

// Settings code, e.g. "SPJ2:0,0,15,5,0,100,100,0,0,0,0,0,0,0,0"
const settingsCode = computed(() => CODE_PREFIX + KEYS.map((k, i) => num(k, DEFAULTS[i])).join(','))
const pasteCode = ref('')
const codeStatus = ref('')

const parseCode = (text) => {
  const trimmed = String(text ?? '').trim()
  const isOldCode = trimmed.toUpperCase().startsWith(OLD_CODE_PREFIX)
  if (!isOldCode && !trimmed.toUpperCase().startsWith(CODE_PREFIX)) return null
  const parts = trimmed.slice(CODE_PREFIX.length).split(',').map(p => p.trim())
  if (parts.length !== (isOldCode ? OLD_CODE_LENGTH : KEYS.length)) return null
  if (isOldCode) parts.push(...DEFAULTS.slice(OLD_CODE_LENGTH))
  const values = parts.map(Number)
  if (!values.every(Number.isInteger)) return null
  if (!values.every((v, i) => v >= RANGES[KEYS[i]][0] && v <= RANGES[KEYS[i]][1])) return null
  return values
}

const applyCode = () => {
  const values = parseCode(pasteCode.value)
  if (!values) {
    codeStatus.value = 'invalid'
    return
  }
  KEYS.forEach((k, i) => { config.value[k] = values[i] })
  codeStatus.value = 'applied'
}

const copyCode = async () => {
  try {
    await navigator.clipboard.writeText(settingsCode.value)
    codeStatus.value = 'copied'
  } catch {
    // Clipboard can be unavailable (e.g. plain HTTP); the code stays selectable in the box
    codeStatus.value = 'copy_failed'
  }
}

// Live update: send changes to the running stream without restarting it
const liveUpdate = ref(true)
const liveStatus = ref('')
let liveTimer = null
let livePending = false

const sendLive = async () => {
  livePending = false
  const body = {}
  KEYS.forEach((k, i) => { body[k] = num(k, DEFAULTS[i]) })
  try {
    const response = await apiFetch('./api/projector', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    })
    liveStatus.value = response.ok ? 'live_ok' : 'live_failed'
  } catch {
    liveStatus.value = 'live_failed'
  }
  // One request at a time, but keep following while a corner or slider is still moving
  liveTimer = null
  if (livePending) scheduleLive()
}

const scheduleLive = () => {
  livePending = true
  liveTimer ??= setTimeout(sendLive, 50)
}

watch(() => KEYS.map(k => config.value[k]), () => {
  if (liveUpdate.value) scheduleLive()
})

onBeforeUnmount(() => clearTimeout(liveTimer))

const sliders = [
  { key: 'projector_margin_left', min: 0, max: 45 },
  { key: 'projector_margin_right', min: 0, max: 45 },
  { key: 'projector_margin_top', min: 0, max: 45 },
  { key: 'projector_margin_bottom', min: 0, max: 45 },
  { key: 'projector_brightness', min: -100, max: 100 },
  { key: 'projector_contrast', min: 0, max: 200 },
  { key: 'projector_saturation', min: 0, max: 200 },
]
</script>

<template>
  <div class="mb-3">
    <h3 class="h5 mt-4">{{ $t("config.projector_header") }}</h3>
    <div class="form-text mb-2">{{ $t("config.projector_desc") }}</div>

    <div class="form-check form-switch mb-2">
      <input class="form-check-input" type="checkbox" role="switch" id="projector_live" v-model="liveUpdate" />
      <label class="form-check-label" for="projector_live">{{ $t("config.projector_live") }}</label>
      <div class="form-text">{{ $t("config.projector_live_desc") }}</div>
      <div class="form-text" v-if="liveUpdate && liveStatus">{{ $t(`config.projector_${liveStatus}`) }}</div>
    </div>

    <div class="form-text mb-1">{{ $t("config.projector_corners_desc") }}</div>
    <svg ref="frame" class="projector-frame mb-2" :viewBox="`0 0 ${FRAME_WIDTH} ${FRAME_HEIGHT}`"
         @pointermove="moveDrag" @pointerup="endDrag" @pointercancel="endDrag">
      <defs>
        <linearGradient id="projector_gradient" x1="0" y1="0" x2="1" y2="1">
          <stop offset="0%" stop-color="#3a7bd5" />
          <stop offset="50%" stop-color="#f2c94c" />
          <stop offset="100%" stop-color="#eb5757" />
        </linearGradient>
      </defs>
      <g class="projector-picture" :style="{ filter: pictureFilter }" @pointerdown.prevent="startDrag($event, null)">
        <polygon :points="outline" fill="url(#projector_gradient)" />
        <polyline v-for="(line, i) in gridLines" :key="i" :points="line" class="projector-grid" />
      </g>
      <polygon :points="baseOutline" class="projector-area" />
      <g v-for="(corner, i) in corners" :key="CORNER_NAMES[i]" class="projector-corner" :class="{ active: activeCorner === i }"
         :id="`projector_handle_${CORNER_NAMES[i]}`" tabindex="0" role="button" :aria-label="$t(`config.projector_corner_${CORNER_NAMES[i]}`)"
         :transform="`translate(${corner.x * FRAME_WIDTH} ${corner.y * FRAME_HEIGHT})`"
         @pointerdown.prevent.stop="startDrag($event, i); $event.currentTarget.focus()" @focus="activeCorner = i" @keydown="nudgeCorner($event, i)">
        <circle r="70" class="projector-hit" />
        <circle r="26" class="projector-dot" />
      </g>
    </svg>
    <div class="form-text text-danger" v-if="!cornersUsable">{{ $t("config.projector_corners_invalid") }}</div>

    <div class="projector-corner-inputs mb-2">
      <div v-for="(name, i) in CORNER_NAMES" :key="name">
        <div class="form-label mb-0">{{ $t(`config.projector_corner_${name}`) }}</div>
        <div class="input-group input-group-sm">
          <span class="input-group-text">X</span>
          <input type="number" class="form-control" min="-1000" max="1000" step="1" :id="CORNER_KEYS[i * 2]" v-model.number="config[CORNER_KEYS[i * 2]]" :aria-label="`${$t(`config.projector_corner_${name}`)} X`" />
          <span class="input-group-text">Y</span>
          <input type="number" class="form-control" min="-1000" max="1000" step="1" :id="CORNER_KEYS[i * 2 + 1]" v-model.number="config[CORNER_KEYS[i * 2 + 1]]" :aria-label="`${$t(`config.projector_corner_${name}`)} Y`" />
        </div>
      </div>
    </div>
    <button type="button" class="btn btn-outline-secondary btn-sm mb-3" id="projector_reset_corners" @click="resetCorners">{{ $t("config.projector_reset_corners") }}</button>

    <div v-for="s in sliders" :key="s.key" class="mb-2">
      <label :for="s.key" class="form-label mb-0">
        {{ $t(`config.${s.key}`) }}: <strong>{{ config[s.key] }}</strong>
      </label>
      <div class="d-flex gap-2 align-items-center">
        <input type="range" class="form-range" :id="s.key" :min="s.min" :max="s.max" step="1" v-model.number="config[s.key]" />
        <input type="number" class="form-control form-control-sm projector-number" :min="s.min" :max="s.max" v-model.number="config[s.key]" :id="`${s.key}_value`" :aria-label="$t(`config.${s.key}`)" />
      </div>
    </div>

    <button type="button" class="btn btn-outline-secondary btn-sm mt-1" id="projector_reset" @click="reset">{{ $t("config.projector_reset") }}</button>

    <div class="mt-3">
      <label for="projector_code" class="form-label mb-0">{{ $t("config.projector_code") }}</label>
      <div class="input-group input-group-sm">
        <input type="text" class="form-control font-monospace" id="projector_code" :value="settingsCode" readonly @focus="$event.target.select()" />
        <button type="button" class="btn btn-outline-primary" id="projector_copy" @click="copyCode">{{ $t("config.projector_copy_code") }}</button>
      </div>
      <div class="input-group input-group-sm mt-2">
        <input type="text" class="form-control font-monospace" id="projector_paste" v-model="pasteCode" :placeholder="settingsCode" :aria-label="$t('config.projector_paste_code')" />
        <button type="button" class="btn btn-outline-primary" id="projector_apply" @click="applyCode">{{ $t("config.projector_apply_code") }}</button>
      </div>
      <div class="form-text" v-if="codeStatus">{{ $t(`config.projector_code_${codeStatus}`) }}</div>
      <div class="form-text">{{ $t("config.projector_code_desc") }}</div>
    </div>
  </div>
</template>

<style scoped>
.projector-frame {
  display: block;
  width: 100%;
  max-width: 720px;
  background: #000;
  border: 1px solid var(--bs-border-color, #888);
  overflow: visible;
  touch-action: none;
  user-select: none;
}
.projector-picture {
  cursor: move;
}
.projector-grid {
  fill: none;
  stroke: rgba(0, 0, 0, 0.45);
  stroke-width: 3;
}
.projector-area {
  fill: none;
  stroke: rgba(255, 255, 255, 0.5);
  stroke-width: 3;
  stroke-dasharray: 14 12;
  pointer-events: none;
}
.projector-corner {
  cursor: grab;
  outline: none;
}
.projector-hit {
  fill: transparent;
}
.projector-dot {
  fill: #fff;
  stroke: #0d6efd;
  stroke-width: 10;
}
.projector-corner.active .projector-dot,
.projector-corner:focus-visible .projector-dot {
  fill: #0d6efd;
  stroke: #fff;
}
.projector-corner-inputs {
  display: grid;
  grid-template-columns: repeat(auto-fit, minmax(15rem, 1fr));
  gap: 0.5rem;
  max-width: 720px;
}
.projector-number {
  width: 5.5rem;
}
</style>
