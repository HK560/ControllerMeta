<template>
  <div class="cm-overlay cm-overlay--motion motion-overlay-root fixed inset-0 overflow-hidden">
    <!-- 保持 1:1 设定比例居中渲染，避免不同 OBS 分辨率下 3D 视野比例失调 -->
    <div class="motion-overlay-stage">
      <MotionOrientation
        ref="motionRef"
        class="cm-motion-stage w-full h-full"
        :overlayMode="true"
      />
    </div>
  </div>
</template>

<script setup>
import { onMounted, onUnmounted, ref } from 'vue';
import MotionOrientation from '../components/MotionOrientation.vue';
import { state } from '../composables/useAppState';

const motionRef = ref(null);

function handleImuData(event) {
  const msg = event.detail;

  // Handle imu_data type (with samples array)
  if (msg.type === 'imu_data' && msg.samples && msg.samples.length > 0) {
    if (motionRef.value) {
      motionRef.value.updateOrientation(msg.samples);
    }
    return;
  }

  // Handle imu_state type (single quaternion frame)
  if (msg.type === 'imu_state' && msg.quaternion) {
    if (motionRef.value) {
      // Convert imu_state format to samples array format
      const sample = {
        qx: msg.quaternion[0],
        qy: msg.quaternion[1],
        qz: msg.quaternion[2],
        qw: msg.quaternion[3],
        ax: msg.accelerometer?.[0] || 0,
        ay: msg.accelerometer?.[1] || 0,
        az: msg.accelerometer?.[2] || 0,
        gx: msg.gyroscope?.[0] || 0,
        gy: msg.gyroscope?.[1] || 0,
        gz: msg.gyroscope?.[2] || 0,
        t: Date.now()
      };
      motionRef.value.updateOrientation([sample]);
    }
  }
}

function handleMotionSettings(event) {
  const msg = event.detail;
  if (msg.type === 'motion_settings' && msg.settings) {
    try {
      const parsedSettings = typeof msg.settings === 'string' ? JSON.parse(msg.settings) : msg.settings;
      if (parsedSettings.autoResetEnabled !== undefined) {
        state.motionSettings.autoResetEnabled = parsedSettings.autoResetEnabled;
      }
      if (parsedSettings.autoResetThreshold !== undefined) {
        state.motionSettings.autoResetThreshold = parsedSettings.autoResetThreshold;
      }
      if (parsedSettings.autoResetTimeMs !== undefined) {
        state.motionSettings.autoResetTimeMs = parsedSettings.autoResetTimeMs;
      }
      if (parsedSettings.resetViewMode) {
        state.motionSettings.resetViewMode = parsedSettings.resetViewMode;
      }
      if (parsedSettings.selectedModel) {
        state.motionSettings.selectedModel = parsedSettings.selectedModel;
      }
    } catch (e) {
      console.error('Failed to parse motion settings in overlay', e);
    }
  }
}

function handleMotionReset(event) {
  const msg = event.detail;
  if (msg.type === 'motion_reset' && motionRef.value) {
    motionRef.value.resetOrientation();
  }
}

onMounted(() => {
  document.body.style.backgroundColor = 'transparent';
  document.documentElement.style.backgroundColor = 'transparent';
  window.addEventListener('imu_data', handleImuData);
  window.addEventListener('motion_settings', handleMotionSettings);
  window.addEventListener('motion_reset', handleMotionReset);
});

onUnmounted(() => {
  window.removeEventListener('imu_data', handleImuData);
  window.removeEventListener('motion_settings', handleMotionSettings);
  window.removeEventListener('motion_reset', handleMotionReset);
});
</script>

<style scoped>
.motion-overlay-root {
  display: flex;
  align-items: center;
  justify-content: center;
}

.motion-overlay-stage {
  width: min(100vw, 100vh);
  height: min(100vw, 100vh);
  flex-shrink: 0;
}

/* Ensure no scrollbars and fully transparent background */
:global(body), :global(html) {
  margin: 0;
  padding: 0;
  overflow: hidden;
  background-color: transparent !important;
}
</style>
