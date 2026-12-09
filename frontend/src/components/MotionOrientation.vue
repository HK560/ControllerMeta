<template>
  <div class="cs-card p-2 flex flex-col" :class="{ 'bg-transparent! border-none! shadow-none! p-0!': overlayMode }">
    <div v-show="!overlayMode" class="flex items-center justify-between mb-1 gap-2">
      <span class="text-xs font-bold uppercase tracking-wider text-(--cs-text-secondary)">
        {{ $t('motion.orientation') }}
      </span>
      <div class="flex items-center gap-1">
        <button data-gp-focusable @click="resetOrientation"
          class="h-5 px-2 rounded bg-(--cs-bg-primary) border border-(--cs-border) text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:border-(--cs-accent-blue) transition-all active:scale-95 flex items-center gap-1">
          <RotateCcw class="h-3 w-3" />
          <span class="text-[10px]">{{ $t('common.reset') }}</span>
        </button>
      </div>
    </div>
    <div v-show="!overlayMode" class=" flex items-center justify-between">
      <CsSelect v-model="state.motionSettings.resetViewMode" :options="viewModeOptions" class="w-20 mr-2" size="sm" />
      <CsSelect v-model="state.motionSettings.selectedModel" :options="modelOptions" class="w-48" size="sm" />
    </div>
    <div v-show="!overlayMode && !hasQuaternion" class="text-[10px] mb-1 text-(--cs-accent-orange)">
      {{ $t('motion.accel_only_hint') }}
    </div>

    <div ref="containerRef" class="flex-1 min-h-0 rounded-lg overflow-hidden"
      :style="overlayMode ? '' : 'aspect-ratio: 1;'" :class="overlayMode ? 'bg-transparent!' : ''" />
    <!-- Auto Reset Controls -->
    <div v-show="!overlayMode" class="mt-2 pt-2 border-t border-(--cs-border) flex items-center justify-between">
      <SquishSwitch
        data-gp-focusable
        size="sm"
        v-model="state.motionSettings.autoResetEnabled"
        :label="$t('motion.auto_reset')"
        label-class="text-[10px] font-bold text-(--cs-text-secondary) hover:text-(--cs-text-primary) uppercase tracking-wider transition-colors"
      />
      <button data-gp-focusable @click="openAutoResetSettings"
        class="p-1 rounded bg-(--cs-bg-primary) border border-(--cs-border) text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:border-(--cs-accent-blue) transition-all active:scale-95"
        title="Settings">
        <Settings class="h-3 w-3" />
      </button>

    </div>

    <AutoResetSettingsDialog ref="settingsDialogRef" />
  </div>
</template>

<script setup>
import { ref, inject, onMounted, onUnmounted, watch, computed } from 'vue'
import { useI18n } from 'vue-i18n'
import {
  Scene, PerspectiveCamera, WebGLRenderer,
  AmbientLight, DirectionalLight, HemisphereLight,
  Group, Quaternion, Euler, Box3, Vector3
} from 'three'
import { RotateCcw, Settings } from 'lucide-vue-next'
import { GLTFLoader } from 'three/examples/jsm/loaders/GLTFLoader.js'
import ps5ModelUrl from '../assets/models/ps5_controller.glb?url'
import ds4ModelUrl from '../assets/models/dualshock_4_playstation_controller.glb?url'
import xboxModelUrl from '../assets/models/xbox_controller.glb?url'
import CsSelect from './CsSelect.vue'
import AutoResetSettingsDialog from './AutoResetSettingsDialog.vue'
import SquishSwitch from './SquishSwitch.vue'

const { t } = useI18n()

const viewModeOptions = computed(() => [
  { label: t('motion.view_front'), value: 'front' },
  { label: t('motion.view_top'), value: 'top' },
  { label: t('motion.view_top45'), value: 'top45' },
  { label: t('motion.view_bottom'), value: 'bottom' },
  { label: t('motion.view_left'), value: 'left' },
  { label: t('motion.view_right'), value: 'right' }
])

const modelOptions = computed(() => [
  { label: t('motion.model_ps5'), value: 'ps5' },
  { label: t('motion.model_ds4'), value: 'ds4' },
  { label: t('motion.model_xbox'), value: 'xbox' }
])

const modelUrls = {
  ps5: ps5ModelUrl,
  ds4: ds4ModelUrl,
  xbox: xboxModelUrl
}

const props = defineProps({
  paused: { type: Boolean, default: false },
  overlayMode: { type: Boolean, default: false },
})

const containerRef = ref(null)

// 非响应式 Three.js 状态
let scene = null
let modelLoadRevision = 0
let camera = null
let renderer = null
let gamepadGroup = null
let targetQuat = new Quaternion()
let currentQuat = new Quaternion()
let offsetQuat = new Quaternion()
let lastRawQuat = new Quaternion()
let viewRotationQuat = new Quaternion()
let rafId = 0
let resizeObserver = null
let hasQuaternion = ref(false)
let currentModelInstance = null

// 获取全局 Application State
const state = inject('globalState')

// Auto-reset States
const settingsDialogRef = ref(null)

let steadyStartTime = 0
let isSteady = false
let lastSampleForDiff = null

watch(() => state.motionResetSignal, (val) => {
  if (val > 0) resetOrientationInternal()
})

watch(() => state.motionSettings?.resetViewMode, (newVal, oldVal) => {
  if (newVal !== oldVal) {
    resetOrientationInternal()
  }
})

watch(() => state.motionSettings?.selectedModel, (newVal, oldVal) => {
  if (newVal !== oldVal) {
    loadModel(newVal)
  }
})

function loadModel(modelKey) {
  if (!gamepadGroup) return;
  const revision = ++modelLoadRevision

  if (currentModelInstance) {
    gamepadGroup.remove(currentModelInstance);
    disposeModel(currentModelInstance)
    currentModelInstance = null;
  }

  const url = modelUrls[modelKey] || modelUrls.ps5;
  const loader = new GLTFLoader()
  loader.load(url, (gltf) => {
    const model = gltf.scene
    // 面板卸载或再次切换模型后，旧加载结果只能释放，不能访问已经销毁的场景。
    if (!gamepadGroup || revision !== modelLoadRevision) {
      disposeModel(model)
      return
    }
    currentModelInstance = model;

    // 自动缩放模型最大边约 1.6
    const box = new Box3().setFromObject(model)
    const size = new Vector3()
    box.getSize(size)
    const maxDim = Math.max(size.x, size.y, size.z)

    if (maxDim > 0) {
      const scale = 1.6 / maxDim
      model.scale.set(scale, scale, scale)
    }

    // 重新计算居中
    box.setFromObject(model)
    const center = new Vector3()
    box.getCenter(center)
    model.position.sub(center)

    // Apply baseline rotation depending on the model exports to align them correctly
    // Depending on when we test, we might adjust baseline Euler rotations here.
    if (modelKey === 'xbox') {
      // Example fix: some sketchfab models are rotated 90deg or 180deg
      // We will leave as is initially but this spot is perfect for corrective rotations
    }

    gamepadGroup.add(model)
  })
}

function disposeModel(model) {
  model.traverse(obj => {
    obj.geometry?.dispose()
    const materials = obj.material ? (Array.isArray(obj.material) ? obj.material : [obj.material]) : []
    for (const material of materials) {
      for (const value of Object.values(material)) if (value?.isTexture) value.dispose()
      material.dispose()
    }
  })
}

/** 初始化 Three.js 场景 */
function init() {
  const container = containerRef.value
  if (!container) return
  const w = container.clientWidth || 280
  const h = container.clientHeight || 280

  scene = new Scene()
  camera = new PerspectiveCamera(40, w / h, 0.1, 100)
  camera.position.set(0, 0.6, 2.8)
  camera.lookAt(0, 0, 0)

  renderer = new WebGLRenderer({ alpha: true, antialias: true })
  renderer.setSize(w, h)
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2))
  renderer.setClearColor(0x000000, 0)
  container.appendChild(renderer.domElement)

  // 灯光
  scene.add(new AmbientLight(0xffffff, 2.0))

  const hemiLight = new HemisphereLight(0xffffff, 0x444444, 1.2)
  hemiLight.position.set(0, 5, 0)
  scene.add(hemiLight)

  const dirLight = new DirectionalLight(0xffffff, 2.0)
  dirLight.position.set(2, 5, 4)
  scene.add(dirLight)

  const backLight = new DirectionalLight(0xffffff, 1.0)
  backLight.position.set(-5, -2, -4)
  scene.add(backLight)

  // 构建模型
  gamepadGroup = new Group()
  scene.add(gamepadGroup)

  loadModel(state.motionSettings.selectedModel || 'ps5')

  // 响应容器尺寸变化
  resizeObserver = new ResizeObserver(entries => {
    const { width, height } = entries[0].contentRect
    if (width > 0 && height > 0 && renderer && camera) {
      renderer.setSize(width, height)
      camera.aspect = width / height
      camera.updateProjectionMatrix()
    }
  })
  resizeObserver.observe(container)

  rafId = requestAnimationFrame(animate)
}

/** 渲染循环 */
function animate() {
  rafId = requestAnimationFrame(animate)
  if (!renderer || !scene || !camera || !gamepadGroup) return

  // Apply base tracking combined with user's selected view rotation
  const finalQuat = new Quaternion().copy(viewRotationQuat).multiply(targetQuat)

  // 自适应平滑插值：运动剧烈时响应快，静止时更平滑
  const angularDistance = currentQuat.angleTo(finalQuat)
  const slerpFactor = angularDistance > 0.1 ? 0.2 : 0.08 // 大角度快速响应，小角度平滑
  currentQuat.slerp(finalQuat, slerpFactor)
  gamepadGroup.quaternion.copy(currentQuat)

  renderer.render(scene, camera)
}

/** 接收 IMU 样本，更新目标姿态 */
function updateOrientation(samples) {
  if (props.paused || !samples?.length) return
  const s = samples[samples.length - 1]

  let rawQuat
  if (s.qw !== undefined) {
    // 有四元数数据（Steam Input 或 Raw HID AHRS 融合）
    hasQuaternion.value = true
    rawQuat = new Quaternion(s.qx, s.qy, s.qz, s.qw)
  } else {
    // 无四元数：从加速度计估算 pitch/roll（无 yaw）
    hasQuaternion.value = false
    const ax = s.ax || 0, ay = s.ay || 0, az = s.az || 0
    // Fix: Swap axis logic if needed based on controller IMU orientation logic
    const pitch = Math.atan2(-ax, Math.sqrt(ay * ay + az * az))
    const roll = Math.atan2(ay, az)
    rawQuat = new Quaternion().setFromEuler(new Euler(pitch, 0, roll, 'XYZ'))
  }

  // 记录原始四元数，用于重置偏移计算
  lastRawQuat.copy(rawQuat)

  // 应用校准偏移计算出当前设备的逻辑姿态 (Identity = device flat)
  targetQuat.copy(offsetQuat).multiply(rawQuat)

  // ------- 自动重置逻辑 -------
  if (state.motionSettings.autoResetEnabled && !props.paused) {
    if (!lastSampleForDiff) {
      lastSampleForDiff = { ...s }
      steadyStartTime = performance.now()
    } else {
      // 检查变化差值 (主要关注陀螺仪变化或加速度剧烈变化)
      let diffG = 0;

      if (s.qw !== undefined && lastSampleForDiff.qw !== undefined) {
        // Steam Input 模式：直接使用四元数计算角距离
        const q1 = new Quaternion(s.qx, s.qy, s.qz, s.qw)
        const q2 = new Quaternion(lastSampleForDiff.qx, lastSampleForDiff.qy, lastSampleForDiff.qz, lastSampleForDiff.qw)

        // 计算两个四元数之间的角距离 (弧度)
        const angle = q1.angleTo(q2);

        // 简单将弧度映射到类似的 diffG 评估体系 (经验系数)
        diffG = angle * 2.0;
      } else {
        // Raw HID 模式：看角速度和加速度
        diffG = Math.max(
          Math.abs((s.gx || 0) - (lastSampleForDiff.gx || 0)) / 1000, // DPS 换算
          Math.abs((s.gy || 0) - (lastSampleForDiff.gy || 0)) / 1000,
          Math.abs((s.gz || 0) - (lastSampleForDiff.gz || 0)) / 1000,
          Math.abs((s.ax || 0) - (lastSampleForDiff.ax || 0)),
          Math.abs((s.ay || 0) - (lastSampleForDiff.ay || 0)),
          Math.abs((s.az || 0) - (lastSampleForDiff.az || 0))
        )
      }

      const now = performance.now()
      if (diffG > state.motionSettings.autoResetThreshold) {
        // 运动剧烈，打破静止状态
        isSteady = false
        steadyStartTime = now
        lastSampleForDiff = { ...s }
      } else {
        // 运动微小
        if (!isSteady) {
          if (now - steadyStartTime > state.motionSettings.autoResetTimeMs) {
            isSteady = true
            resetOrientation() // 自动触发重置
          }
        }
      }
    }
  } else {
    lastSampleForDiff = null
  }
}

/** 重置姿态并应用初始视角旋转 */
function resetOrientation() {
  if (state) {
    state.motionResetSignal++;
  } else {
    resetOrientationInternal()
  }
}

function resetOrientationInternal() {
  // 1. Establish the zero-point for tracking
  offsetQuat.copy(lastRawQuat).invert()
  targetQuat.identity()

  // 2. Set the view rotation based on user selection
  viewRotationQuat.identity()

  // View mode mapping
  switch (state.motionSettings.resetViewMode) {
    case 'front':
      // Default: controller facing towards screen, flat on table
      break;
    case 'top':
      // Look from top down (rotate -90 on X)
      viewRotationQuat.setFromEuler(new Euler(-Math.PI / 2, 0, 0, 'XYZ'))
      break;
    case 'top45':
      // Look from top down at 45 degree angle (rotate -45 on X)
      viewRotationQuat.setFromEuler(new Euler(-Math.PI / 4, 0, 0, 'XYZ'))
      break;
    case 'bottom':
      // Look from bottom up (rotate 90 on X)
      viewRotationQuat.setFromEuler(new Euler(Math.PI / 2, 0, 0, 'XYZ'))
      break;
    case 'left':
      // Look from left side
      viewRotationQuat.setFromEuler(new Euler(0, -Math.PI / 2, 0, 'XYZ'))
      break;
    case 'right':
      // Look from right side
      viewRotationQuat.setFromEuler(new Euler(0, Math.PI / 2, 0, 'XYZ'))
      break;
  }
}

async function openAutoResetSettings() {
  if (settingsDialogRef.value) {
    const res = await settingsDialogRef.value.show(state.motionSettings.autoResetThreshold, state.motionSettings.autoResetTimeMs)
    if (res) {
      state.motionSettings.autoResetThreshold = res.threshold
      state.motionSettings.autoResetTimeMs = res.timeMs
    }
  }
}

defineExpose({ updateOrientation, resetOrientation })

onMounted(() => {
  init()
  // Ensure the saved resetViewMode is applied as the initial view rotation
  resetOrientationInternal()
})

onUnmounted(() => {
  ++modelLoadRevision
  if (rafId) cancelAnimationFrame(rafId)
  if (resizeObserver) {
    resizeObserver.disconnect()
    resizeObserver = null
  }
  if (renderer) {
    renderer.dispose()
    renderer.forceContextLoss()
    const canvas = renderer.domElement
    canvas.parentNode?.removeChild(canvas)
    renderer = null
  }
  if (scene) {
    disposeModel(scene)
    scene = null
  }
  gamepadGroup = null
})
</script>
