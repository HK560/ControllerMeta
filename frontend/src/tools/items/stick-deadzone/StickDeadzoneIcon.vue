<template>
  <!-- 摇杆内死区靶心矢量图标（纯 currentColor，自动适配深浅色主题与悬停高亮） -->
  <svg
    viewBox="0 0 24 24"
    fill="none"
    stroke="currentColor"
    stroke-width="1.75"
    stroke-linecap="round"
    stroke-linejoin="round"
    aria-hidden="true"
  >
    <!-- 外圈满行程边界 -->
    <circle cx="12" cy="12" r="9" opacity="0.45" />
    <!-- 内死区虚线包络圆 -->
    <circle cx="12" cy="12" r="4.5" stroke-dasharray="2.4 2.2" />
    <!-- 四个引导方向外圈刻度 -->
    <path d="M12 2v2.4M12 19.6V22M2 12h2.4M19.6 12H22" />
    <!-- 中心回中圆点 -->
    <circle cx="12" cy="12" r="1.6" fill="currentColor" stroke="none" />
  </svg>
</template>
