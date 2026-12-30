<script setup>
import { computed, onBeforeUnmount, ref, watch } from 'vue'
import { apiFetch } from '../../../fetch_utils'

const props = defineProps({
  platform: String,
  config: Object,
})
const config = ref(props.config)

const num = (key, fallback) => {
  const value = Number(config.value[key])
  return Number.isFinite(value) ? value : fallback
}

// Preview of where the picture lands inside the stream (16:9 frame)
const pictureStyle = computed(() => {
  const left = num('projector_margin_left', 0)
  const right = num('projector_margin_right', 0)
  const top = num('projector_margin_top', 0)
  const bottom = num('projector_margin_bottom', 0)
  const availW = Math.max(1, 100 - left - right)
  const availH = Math.max(1, 100 - top - bottom)
  // Keep the 16:9 picture aspect ratio inside a 16:9 frame
  const scale = Math.min(availW, availH) / 100
  const w = 100 * scale
  const h = 100 * scale
  const brightness = 1 + num('projector_brightness', 0) / 200
  const contrast = num('projector_contrast', 100) / 100
  const saturation = num('projector_saturation', 100) / 100
  return {
    left: `${left + (availW - w) / 2}%`,
    top: `${top + (availH - h) / 2}%`,
    width: `${w}%`,
    height: `${h}%`,
    filter: `brightness(${brightness}) contrast(${contrast}) saturate(${saturation})`,
  }
})

const areaStyle = computed(() => ({
  left: `${num('projector_margin_left', 0)}%`,
  right: `${num('projector_margin_right', 0)}%`,
  top: `${num('projector_margin_top', 0)}%`,
  bottom: `${num('projector_margin_bottom', 0)}%`,
}))

const reset = () => {
  config.value.projector_margin_left = 0
  config.value.projector_margin_right = 0
  config.value.projector_margin_top = 0
  config.value.projector_margin_bottom = 0
  config.value.projector_brightness = 0
  config.value.projector_contrast = 100
  config.value.projector_saturation = 100
}

const CODE_PREFIX = 'SPJ1:'
const KEYS = [
  'projector_margin_left',
  'projector_margin_right',
  'projector_margin_top',
  'projector_margin_bottom',
  'projector_brightness',
  'projector_contrast',
  'projector_saturation',
]
const RANGES = {
  projector_margin_left: [0, 45],
  projector_margin_right: [0, 45],
  projector_margin_top: [0, 45],
  projector_margin_bottom: [0, 45],
  projector_brightness: [-100, 100],
  projector_contrast: [0, 200],
  projector_saturation: [0, 200],
}
const DEFAULTS = [0, 0, 0, 0, 0, 100, 100]

// Settings code, e.g. "SPJ1:0,0,15,5,0,100,100"
const settingsCode = computed(() => CODE_PREFIX + KEYS.map((k, i) => num(k, DEFAULTS[i])).join(','))
const pasteCode = ref('')
const codeStatus = ref('')

const parseCode = (text) => {
  const trimmed = String(text ?? '').trim()
  if (!trimmed.toUpperCase().startsWith(CODE_PREFIX)) return null
  const parts = trimmed.slice(CODE_PREFIX.length).split(',').map(p => p.trim())
  if (parts.length !== KEYS.length) return null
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

const sendLive = async () => {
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
}

watch(() => KEYS.map(k => config.value[k]), () => {
  if (!liveUpdate.value) return
  clearTimeout(liveTimer)
  liveTimer = setTimeout(sendLive, 150)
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

    <div class="projector-frame mb-3" aria-hidden="true">
      <div class="projector-area" :style="areaStyle"></div>
      <div class="projector-picture" :style="pictureStyle"></div>
    </div>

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
  position: relative;
  width: 100%;
  max-width: 480px;
  aspect-ratio: 16 / 9;
  background: #000;
  border: 1px solid var(--bs-border-color, #888);
}
.projector-area {
  position: absolute;
  outline: 1px dashed rgba(255, 255, 255, 0.4);
}
.projector-picture {
  position: absolute;
  background: linear-gradient(135deg, #3a7bd5 0%, #f2c94c 50%, #eb5757 100%);
}
.projector-number {
  width: 5.5rem;
}
</style>
