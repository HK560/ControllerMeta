<template>
  <div class="gamepad-viz relative select-none w-full flex justify-center items-center ">


    <!-- Visualizer Container -->
    <svg viewBox="0 0 400 240" class="w-full drop-shadow-2xl transition-all duration-500" :class="isPopout ? 'max-w-none' : 'max-w-[480px]'" xmlns="http://www.w3.org/2000/svg">
      <defs>
        <filter id="glow" x="-80%" y="-80%" width="260%" height="260%">
          <feGaussianBlur stdDeviation="4" result="coloredBlur"/>
          <feMerge>
            <feMergeNode in="coloredBlur"/>
            <feMergeNode in="SourceGraphic"/>
          </feMerge>
        </filter>
        <radialGradient id="buttonOverlay" cx="50%" cy="50%" r="50%">
          <stop offset="0%" style="stop-color:white;stop-opacity:0.1" />
          <stop offset="100%" style="stop-color:black;stop-opacity:0.05" />
        </radialGradient>
        <!-- Clip path matches trigger shape: 60×22, rx=5, centered at origin -->
        <clipPath id="viz-trigger-clip">
          <rect x="-30" y="-11" width="60" height="22" rx="5" />
        </clipPath>
        <!-- Clip path matches touchpad shape: 100×60, rx=10, centered at origin -->
        <clipPath id="touchpad-clip">
          <rect x="-50" y="-30" width="100" height="60" rx="10" />
        </clipPath>
        <!-- Touchpad drop shadow filter -->
        <filter id="touchpad-shadow" x="-30%" y="-30%" width="160%" height="160%">
          <feDropShadow dx="0" dy="3" stdDeviation="3.5" flood-color="#000000" flood-opacity="0.32" />
        </filter>
      </defs>

      <!-- Minimalist Floating Layout (Centered at 200) -->
      <g class="transition-all duration-300">
        <!-- Xbox / Xbox Symmetrical / Switch Layout Elements -->
        <template v-if="!isPsFamily">
          <!-- Left Side: Stick & Dpad (swapped in xbox-sym) -->
          <g :transform="visualType === 'xbox-sym' ? 'translate(140, 155)' : 'translate(100, 85)'">
            <circle v-if="overlayMode" class="overlay-control-backplate" r="32" />
            <circle r="30" fill="var(--cs-viz-glass)" stroke="var(--cs-viz-stroke)" stroke-width="1.5" />
            <circle :cx="leftStickX * 16" :cy="leftStickY * -16" r="20" :fill="isPressed('l3') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'" :stroke="isPressed('l3') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke-focus)'" stroke-width="3" :filter="isPressed('l3') ? 'url(#glow)' : ''"/>
            <circle :cx="leftStickX * 16" :cy="leftStickY * -16" r="20" fill="url(#buttonOverlay)" />
          </g>

          <g :transform="visualType === 'xbox-sym' ? 'translate(100, 85)' : 'translate(140, 155)'">
            <circle r="30" fill="var(--cs-viz-glass)" stroke="var(--cs-viz-stroke)" stroke-width="1" stroke-dasharray="3,3" opacity="0.5" />
            <rect x="-8" y="-25" width="16" height="15" rx="3" :fill="isPressed('up') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'" :stroke="isPressed('up') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'" stroke-width="2" class="transition-all duration-100" :transform="isPressed('up') ? 'translate(0, 1.5)' : ''" :filter="isPressed('up') ? 'url(#glow)' : ''" />
            <rect x="-8" y="10" width="16" height="15" rx="3" :fill="isPressed('down') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'" :stroke="isPressed('down') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'" stroke-width="2" class="transition-all duration-100" :transform="isPressed('down') ? 'translate(0, -1.5)' : ''" :filter="isPressed('down') ? 'url(#glow)' : ''" />
            <rect x="-25" y="-8" width="15" height="16" rx="3" :fill="isPressed('left') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'" :stroke="isPressed('left') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'" stroke-width="2" class="transition-all duration-100" :transform="isPressed('left') ? 'translate(1.5, 0)' : ''" :filter="isPressed('left') ? 'url(#glow)' : ''" />
            <rect x="10" y="-8" width="15" height="16" rx="3" :fill="isPressed('right') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'" :stroke="isPressed('right') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'" stroke-width="2" class="transition-all duration-100" :transform="isPressed('right') ? 'translate(-1.5, 0)' : ''" :filter="isPressed('right') ? 'url(#glow)' : ''" />
          </g>

          <!-- Right Side: Buttons (300) & Stick (260) -->
          <g transform="translate(300, 85)">
            <circle r="38" fill="var(--cs-viz-glass)" stroke="var(--cs-viz-stroke)" stroke-width="1.5" stroke-dasharray="4,4" opacity="0.3" />
            <g v-for="btn in faceButtons" :key="btn.key" :transform="`translate(${btn.x}, ${btn.y}) ${isPressed(btn.key) ? 'scale(0.92)' : ''}`" class="transition-all duration-75">
              <circle r="12" :fill="isPressed(btn.key) ? btn.color : 'var(--cs-viz-bg)'" :stroke="isPressed(btn.key) ? btn.color : 'var(--cs-viz-stroke)'" stroke-width="2.5" :filter="isPressed(btn.key) ? 'url(#glow)' : ''" />
              <circle r="12" fill="url(#buttonOverlay)" />
              <text y="4" text-anchor="middle" :fill="isPressed(btn.key) ? 'white' : 'var(--cs-viz-text)'" font-size="11" font-weight="900" class="uppercase">{{ btn.label }}</text>
            </g>
          </g>

          <g transform="translate(260, 155)">
            <circle v-if="overlayMode" class="overlay-control-backplate" r="32" />
            <circle r="30" fill="var(--cs-viz-glass)" stroke="var(--cs-viz-stroke)" stroke-width="1.5" />
            <circle :cx="rightStickX * 16" :cy="rightStickY * -16" r="20" :fill="isPressed('r3') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'" :stroke="isPressed('r3') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke-focus)'" stroke-width="3" :filter="isPressed('r3') ? 'url(#glow)' : ''"/>
            <circle :cx="rightStickX * 16" :cy="rightStickY * -16" r="20" fill="url(#buttonOverlay)" />
          </g>

          <!-- LT/ZL Trigger — 60×22 pill, fills bottom-up -->
          <g transform="translate(100, 16)">
            <rect x="-30" y="-11" width="60" height="22" rx="5"
              fill="var(--cs-viz-bg)"
              :stroke="triggerL > 0 ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="1.5"
              :filter="triggerL > 0 ? 'url(#glow)' : ''" />
            <rect x="-30" :y="11 - triggerLH" width="60" :height="triggerLH"
              fill="var(--cs-accent-blue)" clip-path="url(#viz-trigger-clip)" opacity="0.85" />
            <text x="0" y="0" text-anchor="middle" dominant-baseline="middle"
              :fill="triggerL > 0 ? 'white' : 'var(--cs-viz-text)'"
              font-size="7" font-weight="bold" :opacity="triggerL > 0 ? 0.9 : 0.55">{{ triggerLabels.l }}</text>
          </g>
          <!-- RT/ZR Trigger -->
          <g transform="translate(300, 16)">
            <rect x="-30" y="-11" width="60" height="22" rx="5"
              fill="var(--cs-viz-bg)"
              :stroke="triggerR > 0 ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="1.5"
              :filter="triggerR > 0 ? 'url(#glow)' : ''" />
            <rect x="-30" :y="11 - triggerRH" width="60" :height="triggerRH"
              fill="var(--cs-accent-blue)" clip-path="url(#viz-trigger-clip)" opacity="0.85" />
            <text x="0" y="0" text-anchor="middle" dominant-baseline="middle"
              :fill="triggerR > 0 ? 'white' : 'var(--cs-viz-text)'"
              font-size="7" font-weight="bold" :opacity="triggerR > 0 ? 0.9 : 0.55">{{ triggerLabels.r }}</text>
          </g>

          <!-- LB Bumper — wide pill, fully rounded ends -->
          <g class="transition-all duration-150" :transform="`translate(100, 38) ${isPressed('lb') ? 'translate(0, 2)' : ''}`">
            <rect x="-30" y="-6" width="60" height="13" rx="6.5"
              :fill="isPressed('lb') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
              :stroke="isPressed('lb') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="1.5" :filter="isPressed('lb') ? 'url(#glow)' : ''" />
            <text x="0" y="0.5" text-anchor="middle" dominant-baseline="middle"
              :fill="isPressed('lb') ? 'white' : 'var(--cs-viz-text)'"
              font-size="8" font-weight="bold" :opacity="isPressed('lb') ? 0.9 : 0.6">LB</text>
          </g>
          <!-- RB Bumper -->
          <g class="transition-all duration-150" :transform="`translate(300, 38) ${isPressed('rb') ? 'translate(0, 2)' : ''}`">
            <rect x="-30" y="-6" width="60" height="13" rx="6.5"
              :fill="isPressed('rb') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
              :stroke="isPressed('rb') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="1.5" :filter="isPressed('rb') ? 'url(#glow)' : ''" />
            <text x="0" y="0.5" text-anchor="middle" dominant-baseline="middle"
              :fill="isPressed('rb') ? 'white' : 'var(--cs-viz-text)'"
              font-size="8" font-weight="bold" :opacity="isPressed('rb') ? 0.9 : 0.6">RB</text>
          </g>

          <!-- Mid Buttons (Centered at 200) -->
          <g transform="translate(200, 80)">
            <!-- Back Button -->
            <g transform="translate(-25, 5)" class="transition-all duration-100" :transform="isPressed('back') ? 'scale(0.85)' : ''">
              <circle r="7" :fill="isPressed('back') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'" :stroke="isPressed('back') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'" stroke-width="1.8" :filter="isPressed('back') ? 'url(#glow)' : ''" />
            </g>
            <!-- Start Button -->
            <g transform="translate(25, 5)" class="transition-all duration-100" :transform="isPressed('start') ? 'scale(0.85)' : ''">
              <circle r="7" :fill="isPressed('start') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'" :stroke="isPressed('start') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'" stroke-width="1.8" :filter="isPressed('start') ? 'url(#glow)' : ''" />
            </g>
            <!-- Guide Button -->
            <g transform="translate(0, -15)" class="transition-all duration-100" :transform="isPressed('guide') ? 'scale(0.9)' : ''">
              <circle r="14" :fill="isPressed('guide') ? 'var(--cs-text-primary)' : 'var(--cs-viz-bg)'" :stroke="isPressed('guide') ? 'var(--cs-text-primary)' : 'var(--cs-viz-stroke)'" stroke-width="2.5" :filter="isPressed('guide') ? 'url(#glow)' : ''" />
            </g>
          </g>
        </template>

        <!-- PlayStation Layout Elements (Centered at 200) -->
        <template v-else>
          <!-- Left: Dpad (100) and Stick (150) -->
          <g transform="translate(100, 95)">
            <rect x="-8" y="-26" width="16" height="18" rx="2"
              :fill="isPressed('up') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
              :stroke="isPressed('up') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="2" class="transition-all duration-100"
              :transform="isPressed('up') ? 'translate(0, 2)' : ''"
              :filter="isPressed('up') ? 'url(#glow)' : ''" />
            <rect x="-8" y="8" width="16" height="18" rx="2"
              :fill="isPressed('down') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
              :stroke="isPressed('down') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="2" class="transition-all duration-100"
              :transform="isPressed('down') ? 'translate(0, -2)' : ''"
              :filter="isPressed('down') ? 'url(#glow)' : ''" />
            <rect x="-26" y="-8" width="18" height="16" rx="2"
              :fill="isPressed('left') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
              :stroke="isPressed('left') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="2" class="transition-all duration-100"
              :transform="isPressed('left') ? 'translate(2, 0)' : ''"
              :filter="isPressed('left') ? 'url(#glow)' : ''" />
            <rect x="8" y="-8" width="18" height="16" rx="2"
              :fill="isPressed('right') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
              :stroke="isPressed('right') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="2" class="transition-all duration-100"
              :transform="isPressed('right') ? 'translate(-2, 0)' : ''"
              :filter="isPressed('right') ? 'url(#glow)' : ''" />
          </g>
          <!-- DSE Fn Keys (Rendered below sticks) -->
          <template v-if="visualType === 'dse'">
            <!-- Left Fn (FnL) -->
            <g transform="translate(150, 186)">
              <g class="transition-all duration-100" :transform="isPressed('fn_left') ? 'scale(0.94)' : ''">
                <path d="M -15,-10 L 15,-10 Q 16,-10 15.5,-8 L 11,9 Q 10,11 7.5,11 L -7.5,11 Q -10,11 -11,9 L -15.5,-8 Q -16,-10 -15,-10 Z"
                  :fill="isPressed('fn_left') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
                  :stroke="isPressed('fn_left') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                  stroke-width="1.5"
                  :filter="isPressed('fn_left') ? 'url(#glow)' : ''" />
              </g>
            </g>

            <!-- Right Fn (FnR) -->
            <g transform="translate(250, 186)">
              <g class="transition-all duration-100" :transform="isPressed('fn_right') ? 'scale(0.94)' : ''">
                <path d="M -15,-10 L 15,-10 Q 16,-10 15.5,-8 L 11,9 Q 10,11 7.5,11 L -7.5,11 Q -10,11 -11,9 L -15.5,-8 Q -16,-10 -15,-10 Z"
                  :fill="isPressed('fn_right') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
                  :stroke="isPressed('fn_right') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                  stroke-width="1.5"
                  :filter="isPressed('fn_right') ? 'url(#glow)' : ''" />
              </g>
            </g>
          </template>

          <g transform="translate(150, 155)">
            <circle v-if="overlayMode" class="overlay-control-backplate" r="32" />
            <circle r="30" fill="var(--cs-viz-bg)" stroke="var(--cs-viz-stroke)" stroke-width="1.5" />
            <circle r="30" fill="var(--cs-viz-glass)" />
            <circle :cx="leftStickX * 16" :cy="leftStickY * -16" r="20"
              :fill="isPressed('l3') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
              :stroke="isPressed('l3') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke-focus)'"
              stroke-width="3"
              :filter="isPressed('l3') ? 'url(#glow)' : ''" />
          </g>

          <!-- Right: Buttons (300) and Stick (250) -->
          <g transform="translate(300, 95)">
            <circle r="38" fill="var(--cs-viz-glass)" stroke="var(--cs-viz-stroke)" stroke-width="1.5" stroke-dasharray="4,4" opacity="0.3" />
            <g :transform="isPressed('y') ? 'scale(0.9) translate(0, -22)' : 'translate(0, -22)'" class="transition-all duration-100"><circle r="12" :fill="isPressed('y') ? 'var(--cs-accent-green)' : 'var(--cs-viz-bg)'" :stroke="isPressed('y') ? 'var(--cs-accent-green)' : 'var(--cs-viz-stroke)'" stroke-width="2.5" :filter="isPressed('y') ? 'url(#glow)' : ''"/><path d="M0,-5 L-5,4 L5,4 Z" fill="none" :stroke="isPressed('y') ? 'white' : 'var(--cs-viz-text)'" stroke-width="1.5" /></g>
            <g :transform="isPressed('b') ? 'scale(0.9) translate(22, 0)' : 'translate(22, 0)'" class="transition-all duration-100"><circle r="12" :fill="isPressed('b') ? 'var(--cs-accent-red)' : 'var(--cs-viz-bg)'" :stroke="isPressed('b') ? 'var(--cs-accent-red)' : 'var(--cs-viz-stroke)'" stroke-width="2.5" :filter="isPressed('b') ? 'url(#glow)' : ''"/><circle r="5" fill="none" :stroke="isPressed('b') ? 'white' : 'var(--cs-viz-text)'" stroke-width="1.5" /></g>
            <g :transform="isPressed('a') ? 'scale(0.9) translate(0, 22)' : 'translate(0, 22)'" class="transition-all duration-100"><circle r="12" :fill="isPressed('a') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'" :stroke="isPressed('a') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'" stroke-width="2.5" :filter="isPressed('a') ? 'url(#glow)' : ''"/><path d="M-4,-4 L4,4 M4,-4 L-4,4" fill="none" :stroke="isPressed('a') ? 'white' : 'var(--cs-viz-text)'" stroke-width="2.5" /></g>
            <g :transform="isPressed('x') ? 'scale(0.9) translate(-22, 0)' : 'translate(-22, 0)'" class="transition-all duration-100"><circle r="12" :fill="isPressed('x') ? 'var(--cs-accent-purple)' : 'var(--cs-viz-bg)'" :stroke="isPressed('x') ? 'var(--cs-accent-purple)' : 'var(--cs-viz-stroke)'" stroke-width="2.5" :filter="isPressed('x') ? 'url(#glow)' : ''"/><rect x="-4.5" y="-4.5" width="9" height="9" rx="1" fill="none" :stroke="isPressed('x') ? 'white' : 'var(--cs-viz-text)'" stroke-width="1.5" /></g>
          </g>
          <g transform="translate(250, 155)">
            <circle v-if="overlayMode" class="overlay-control-backplate" r="32" />
            <circle r="30" fill="var(--cs-viz-bg)" stroke="var(--cs-viz-stroke)" stroke-width="1.5" />
            <circle r="30" fill="var(--cs-viz-glass)" />
            <circle :cx="rightStickX * 16" :cy="rightStickY * -16" r="20"
              :fill="isPressed('r3') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
              :stroke="isPressed('r3') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke-focus)'"
              stroke-width="3"
              :filter="isPressed('r3') ? 'url(#glow)' : ''" />
          </g>

          <!-- L2 Trigger — 60×22 pill, fills bottom-up -->
          <g transform="translate(100, 16)">
            <rect x="-30" y="-11" width="60" height="22" rx="5"
              fill="var(--cs-viz-bg)"
              :stroke="triggerL > 0 ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="1.5"
              :filter="triggerL > 0 ? 'url(#glow)' : ''" />
            <rect x="-30" :y="11 - triggerLH" width="60" :height="triggerLH"
              fill="var(--cs-accent-blue)" clip-path="url(#viz-trigger-clip)" opacity="0.85" />
            <text x="0" y="0" text-anchor="middle" dominant-baseline="middle"
              :fill="triggerL > 0 ? 'white' : 'var(--cs-viz-text)'"
              font-size="7" font-weight="bold" :opacity="triggerL > 0 ? 0.9 : 0.55">L2</text>
          </g>
          <!-- R2 Trigger -->
          <g transform="translate(300, 16)">
            <rect x="-30" y="-11" width="60" height="22" rx="5"
              fill="var(--cs-viz-bg)"
              :stroke="triggerR > 0 ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="1.5"
              :filter="triggerR > 0 ? 'url(#glow)' : ''" />
            <rect x="-30" :y="11 - triggerRH" width="60" :height="triggerRH"
              fill="var(--cs-accent-blue)" clip-path="url(#viz-trigger-clip)" opacity="0.85" />
            <text x="0" y="0" text-anchor="middle" dominant-baseline="middle"
              :fill="triggerR > 0 ? 'white' : 'var(--cs-viz-text)'"
              font-size="7" font-weight="bold" :opacity="triggerR > 0 ? 0.9 : 0.55">R2</text>
          </g>

          <!-- L1 Bumper — wide pill, fully rounded ends -->
          <g class="transition-all duration-150" :transform="`translate(100, 38) ${isPressed('lb') ? 'translate(0, 2)' : ''}`">
            <rect x="-30" y="-6" width="60" height="13" rx="6.5"
              :fill="isPressed('lb') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
              :stroke="isPressed('lb') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="1.5" :filter="isPressed('lb') ? 'url(#glow)' : ''" />
            <text x="0" y="0.5" text-anchor="middle" dominant-baseline="middle"
              :fill="isPressed('lb') ? 'white' : 'var(--cs-viz-text)'"
              font-size="8" font-weight="bold" :opacity="isPressed('lb') ? 0.9 : 0.6">L1</text>
          </g>
          <!-- R1 Bumper -->
          <g class="transition-all duration-150" :transform="`translate(300, 38) ${isPressed('rb') ? 'translate(0, 2)' : ''}`">
            <rect x="-30" y="-6" width="60" height="13" rx="6.5"
              :fill="isPressed('rb') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
              :stroke="isPressed('rb') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
              stroke-width="1.5" :filter="isPressed('rb') ? 'url(#glow)' : ''" />
            <text x="0" y="0.5" text-anchor="middle" dominant-baseline="middle"
              :fill="isPressed('rb') ? 'white' : 'var(--cs-viz-text)'"
              font-size="8" font-weight="bold" :opacity="isPressed('rb') ? 0.9 : 0.6">R1</text>
          </g>

          <!-- DSE Trigger Stops (物理扳机锁检测滑块) -->
          <template v-if="visualType === 'dse'">
            <!-- Left Trigger Stop (L2) -->
            <g transform="translate(145, 26)">
              <title>{{ t('layout.dse_trigger_stop_l') }}: {{ stopLText }}</title>
              <rect v-if="overlayMode" class="overlay-control-backplate" x="-5" y="-14" width="10" height="28" rx="5" />
              <!-- Track Slot -->
              <rect x="-4" y="-13" width="8" height="26" rx="4"
                fill="var(--cs-viz-bg)" stroke="var(--cs-viz-stroke)" stroke-width="1.2" />
              <!-- Tick Marks (Facing inward to the right, decreasing tiers) -->
              <line x1="5.5" y1="-7.5" x2="10" y2="-7.5"
                :stroke="(props.triggerStopL ?? 0) === 0 ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                :stroke-width="(props.triggerStopL ?? 0) === 0 ? '1.8' : '1.2'"
                stroke-linecap="round" class="transition-colors duration-200" />
              <line x1="5.5" y1="0" x2="8.5" y2="0"
                :stroke="(props.triggerStopL ?? 0) === 1 ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                :stroke-width="(props.triggerStopL ?? 0) === 1 ? '1.8' : '1.2'"
                stroke-linecap="round" class="transition-colors duration-200" />
              <line x1="5.5" y1="7.5" x2="7" y2="7.5"
                :stroke="(props.triggerStopL ?? 0) === 2 ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                :stroke-width="(props.triggerStopL ?? 0) === 2 ? '1.8' : '1.2'"
                stroke-linecap="round" class="transition-colors duration-200" />
              <!-- Slider Knob -->
              <g class="transition-all duration-200" :transform="`translate(0, ${stopLPos})`">
                <rect x="-2.5" y="-3.5" width="5" height="7" rx="2.5"
                  fill="var(--cs-accent-blue)" stroke="var(--cs-accent-blue)"
                  stroke-width="1" filter="url(#glow)" />
                <line x1="0" y1="-1.5" x2="0" y2="1.5" stroke="var(--cs-viz-bg)" stroke-width="0.8" stroke-linecap="round" />
              </g>
            </g>

            <!-- Right Trigger Stop (R2) -->
            <g transform="translate(255, 26)">
              <title>{{ t('layout.dse_trigger_stop_r') }}: {{ stopRText }}</title>
              <rect v-if="overlayMode" class="overlay-control-backplate" x="-5" y="-14" width="10" height="28" rx="5" />
              <!-- Track Slot -->
              <rect x="-4" y="-13" width="8" height="26" rx="4"
                fill="var(--cs-viz-bg)" stroke="var(--cs-viz-stroke)" stroke-width="1.2" />
              <!-- Tick Marks (Facing inward to the left, decreasing tiers) -->
              <line x1="-10" y1="-7.5" x2="-5.5" y2="-7.5"
                :stroke="(props.triggerStopR ?? 0) === 0 ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                :stroke-width="(props.triggerStopR ?? 0) === 0 ? '1.8' : '1.2'"
                stroke-linecap="round" class="transition-colors duration-200" />
              <line x1="-8.5" y1="0" x2="-5.5" y2="0"
                :stroke="(props.triggerStopR ?? 0) === 1 ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                :stroke-width="(props.triggerStopR ?? 0) === 1 ? '1.8' : '1.2'"
                stroke-linecap="round" class="transition-colors duration-200" />
              <line x1="-7" y1="7.5" x2="-5.5" y2="7.5"
                :stroke="(props.triggerStopR ?? 0) === 2 ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                :stroke-width="(props.triggerStopR ?? 0) === 2 ? '1.8' : '1.2'"
                stroke-linecap="round" class="transition-colors duration-200" />
              <!-- Slider Knob -->
              <g class="transition-all duration-200" :transform="`translate(0, ${stopRPos})`">
                <rect x="-2.5" y="-3.5" width="5" height="7" rx="2.5"
                  fill="var(--cs-accent-blue)" stroke="var(--cs-accent-blue)"
                  stroke-width="1" filter="url(#glow)" />
                <line x1="0" y1="-1.5" x2="0" y2="1.5" stroke="var(--cs-viz-bg)" stroke-width="0.8" stroke-linecap="round" />
              </g>
            </g>
          </template>

          <!-- Hub Elements -->
          <!-- Touchpad -->
          <g transform="translate(200, 87)">
            <g class="transition-all duration-100" :transform="isPressed('touchpad') ? 'scale(0.98)' : ''">
              <!-- Touchpad baseplate with shadow (semi-transparent) -->
              <rect x="-50" y="-30" width="100" height="60" rx="10"
                fill="var(--cs-viz-bg)"
                fill-opacity="0.65"
                filter="url(#touchpad-shadow)" />
              <!-- Subtle gradient overlay -->
              <rect x="-50" y="-30" width="100" height="60" rx="10"
                fill="url(#buttonOverlay)"
                opacity="0.4" />
              <!-- Interactive stroke & press feedback -->
              <rect x="-50" y="-30" width="100" height="60" rx="10"
                :fill="isPressed('touchpad') ? 'rgba(79, 140, 255, 0.18)' : 'transparent'"
                :stroke="isPressed('touchpad') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                stroke-width="2"
                :filter="isPressed('touchpad') ? 'url(#glow)' : ''" />
            </g>
          </g>

          <!-- Back (Share) -->
          <g transform="translate(138, 65)">
            <g class="transition-all duration-100" :transform="isPressed('back') ? 'scale(0.85)' : ''">
              <rect x="-6" y="-12" width="12" height="24" rx="6" transform="rotate(-15)"
                :fill="isPressed('back') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
                :stroke="isPressed('back') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                stroke-width="2"
                :filter="isPressed('back') ? 'url(#glow)' : ''" />
            </g>
          </g>
          <!-- Start (Options) -->
          <g transform="translate(262, 65)">
            <g class="transition-all duration-100" :transform="isPressed('start') ? 'scale(0.85)' : ''">
              <rect x="-6" y="-12" width="12" height="24" rx="6" transform="rotate(15)"
                :fill="isPressed('start') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
                :stroke="isPressed('start') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                stroke-width="2"
                :filter="isPressed('start') ? 'url(#glow)' : ''" />
            </g>
          </g>
          <!-- PS Button / Guide -->
          <g transform="translate(200, 132)">
            <g class="transition-all duration-100" :transform="isPressed('guide') ? 'scale(0.9)' : ''">
              <circle r="12"
                :fill="isPressed('guide') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
                :stroke="isPressed('guide') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                stroke-width="2.5"
                :filter="isPressed('guide') ? 'url(#glow)' : ''" />
            </g>
          </g>

          <!-- Mic Mute Button (DS5 & DSE) -->
          <g v-if="visualType === 'ds5' || visualType === 'dse'" transform="translate(200, 151)">
            <g class="transition-all duration-100" :transform="isPressed('mute') ? 'scale(0.9)' : ''">
              <rect x="-8" y="-3" width="16" height="6" rx="3"
                :fill="isPressed('mute') ? 'var(--cs-accent-orange)' : 'var(--cs-viz-bg)'"
                :stroke="isPressed('mute') ? 'var(--cs-accent-orange)' : 'var(--cs-viz-stroke)'"
                stroke-width="1.5"
                :filter="isPressed('mute') ? 'url(#glow)' : ''" />
            </g>
          </g>

          <!-- DSE Back Paddles (Outer side of sticks) -->
          <template v-if="visualType === 'dse'">
            <!-- Left Back Paddle (BL) -->
            <g transform="translate(90, 172)">
              <g class="transition-all duration-100" :transform="isPressed('paddle_left') ? 'scale(0.94)' : ''">
                <path d="M 21.5 -10.5 L -11 -10.5 C -18.2 -10.5, -23 -5.5, -23 -1.5 C -23 5.2, -19 10.5, -13.5 10.5 C -5.5 10.5, -0.8 -0.2, 7 -0.2 L 21.5 -0.2 Q 22.5 -0.2, 22.5 -1.5 L 22.5 -9.2 Q 22.5 -10.5, 21.5 -10.5 Z"
                  :fill="isPressed('paddle_left') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
                  :stroke="isPressed('paddle_left') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                  stroke-width="1.5"
                  :filter="isPressed('paddle_left') ? 'url(#glow)' : ''" />
              </g>
            </g>

            <!-- Right Back Paddle (BR) -->
            <g transform="translate(310, 172) scale(-1, 1)">
              <g class="transition-all duration-100" :transform="isPressed('paddle_right') ? 'scale(0.94)' : ''">
                <path d="M 21.5 -10.5 L -11 -10.5 C -18.2 -10.5, -23 -5.5, -23 -1.5 C -23 5.2, -19 10.5, -13.5 10.5 C -5.5 10.5, -0.8 -0.2, 7 -0.2 L 21.5 -0.2 Q 22.5 -0.2, 22.5 -1.5 L 22.5 -9.2 Q 22.5 -10.5, 21.5 -10.5 Z"
                  :fill="isPressed('paddle_right') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-bg)'"
                  :stroke="isPressed('paddle_right') ? 'var(--cs-accent-blue)' : 'var(--cs-viz-stroke)'"
                  stroke-width="1.5"
                  :filter="isPressed('paddle_right') ? 'url(#glow)' : ''" />
              </g>
            </g>
          </template>

          <!-- Touchpad Points (Drawn on top of everything else in the PlayStation layout to ensure high hierarchy) -->
          <g transform="translate(200, 87)">
            <template v-for="pt in touchpad" :key="pt.id">
              <g v-if="pt.active">
                <!-- Touch point glow and outer ring -->
                <circle
                  :cx="(pt.x / 1919) * 100 - 50"
                  :cy="(pt.y / 1079) * 60 - 30"
                  r="7"
                  fill="var(--cs-accent-blue)"
                  opacity="0.9"
                  :filter="'url(#glow)'"
                />
              </g>
            </template>
          </g>

        </template>
      </g>
    </svg>

    <!-- Status Bar -->
    <div v-if="!hideStatusBar" class="absolute bottom-0 left-0 right-0 flex justify-center items-center gap-4 px-6 text-[10px] font-black tracking-[0.2em]">
      <div class="h-px flex-1 bg-linear-to-r from-transparent via-(--cs-border) to-transparent opacity-20"></div>
      <div ref="switcherRef" class="relative">
        <!-- Layout Switcher Popover -->
        <div
          v-if="menuOpen"
          class="absolute bottom-full left-1/2 -translate-x-1/2 mb-2 min-w-[210px] rounded-xl bg-(--cs-bg-card) border border-(--cs-border) shadow-2xl p-1.5 z-30 flex flex-col gap-0.5 tracking-normal font-semibold text-xs"
          role="menu"
        >
          <button
            v-for="opt in layoutOptions"
            :key="opt.id"
            type="button"
            role="menuitemradio"
            :aria-checked="manualLayoutOverride === opt.id"
            class="w-full flex items-center justify-between gap-2.5 px-2.5 py-1.5 rounded-lg text-left transition-colors cursor-pointer"
            :class="manualLayoutOverride === opt.id
              ? 'bg-(--cs-accent-blue)/15 text-(--cs-text-primary)'
              : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'"
            @click="selectLayout(opt.id)"
          >
            <span class="flex items-center gap-2 min-w-0">
              <span :class="['w-2 h-2 rounded-full shrink-0', opt.statusColor]"></span>
              <span class="truncate">{{ opt.name }}</span>
            </span>
            <Check v-if="manualLayoutOverride === opt.id" class="w-3.5 h-3.5 text-(--cs-accent-blue) shrink-0" />
          </button>
        </div>

        <CsTooltip :text="t('layout.switch_hint')" position="top" :disabled="menuOpen">
          <button
            type="button"
            data-gp-focusable
            :aria-expanded="menuOpen"
            aria-haspopup="menu"
            class="flex items-center gap-2.5 bg-(--cs-bg-card) border border-(--cs-border) hover:border-(--cs-accent-blue)/60 px-4 py-1.5 rounded-full shadow-lg transition-colors cursor-pointer"
            @click="menuOpen = !menuOpen"
          >
            <div :class="['w-2 h-2 rounded-full', layoutInfo.statusColor]"></div>
            <span class="text-(--cs-text-secondary) uppercase">{{ layoutInfo.name }}</span>
            <ChevronUp class="w-3 h-3 text-(--cs-text-secondary) transition-transform duration-150" :class="menuOpen ? 'rotate-180' : ''" />
          </button>
        </CsTooltip>
      </div>
      <div class="h-px flex-1 bg-linear-to-l from-transparent via-(--cs-border) to-transparent opacity-20"></div>
    </div>
  </div>
</template>

<script setup>
import { ref, computed, onMounted, onBeforeUnmount } from 'vue'
import { useI18n } from 'vue-i18n'
import { Check, ChevronUp } from 'lucide-vue-next'
import CsTooltip from './CsTooltip.vue'
import { CM_BTN } from '../utils/GamepadButtons'
import {
  isManualVisualizerLayout,
  loadSavedManualLayout,
  normalizeManualVisualizerLayout,
  resolveGamepadOverlayForcedLayout,
  resolveVisualizerLayout,
  VISUALIZER_LAYOUT_OPTIONS,
  VISUALIZER_LAYOUT_STORAGE_KEY,
} from '../utils/visualizerLayout'

// 模块级共享状态：主界面与弹出窗口保持同步
const manualLayoutOverride = ref(loadSavedManualLayout())
// 覆盖层接收主程序通过 SSE 同步过来的布局设置
const syncedOverlayLayout = ref('auto')

const props = defineProps({
  buttons: { type: Number, default: 0 },
  leftStickX: { type: Number, default: 0 },
  leftStickY: { type: Number, default: 0 },
  rightStickX: { type: Number, default: 0 },
  rightStickY: { type: Number, default: 0 },
  profileName: { type: String, default: 'Generic' },
  triggerL: { type: Number, default: 0 },
  triggerR: { type: Number, default: 0 },
  triggerStopL: { type: Number, default: undefined },
  triggerStopR: { type: Number, default: undefined },
  hideStatusBar: { type: Boolean, default: false },
  isPopout: { type: Boolean, default: false },
  overlayMode: { type: Boolean, default: false },
  layoutType: { type: String, default: '' },
  touchpad: { type: Array, default: () => [] },
})

const menuOpen = ref(false)
const switcherRef = ref(null)

const forcedOverlayLayout = typeof window !== 'undefined'
  ? resolveGamepadOverlayForcedLayout(window.location.href)
  : null

function selectLayout(id) {
  manualLayoutOverride.value = id
  menuOpen.value = false
  try {
    localStorage.setItem(VISUALIZER_LAYOUT_STORAGE_KEY, id)
  } catch {
    // 忽略存储异常
  }
  if (typeof window !== 'undefined' && window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'update_overlay_visualizer_layout',
      layout: id,
    }))
  }
}

function handleSyncedVisualizerLayout(event) {
  const normalized = normalizeManualVisualizerLayout(event?.detail)
  if (normalized) {
    syncedOverlayLayout.value = normalized
  }
}

function handleDocumentClick(event) {
  if (!menuOpen.value || !switcherRef.value) return
  if (!switcherRef.value.contains(event.target)) {
    menuOpen.value = false
  }
}

function handleDocumentKeydown(event) {
  if (menuOpen.value && event.key === 'Escape') {
    menuOpen.value = false
  }
}

onMounted(() => {
  document.addEventListener('pointerdown', handleDocumentClick)
  document.addEventListener('keydown', handleDocumentKeydown)
  window.addEventListener('visualizer_layout', handleSyncedVisualizerLayout)
})

onBeforeUnmount(() => {
  document.removeEventListener('pointerdown', handleDocumentClick)
  document.removeEventListener('keydown', handleDocumentKeydown)
  window.removeEventListener('visualizer_layout', handleSyncedVisualizerLayout)
})

const visualType = computed(() => {
  const manual = props.overlayMode
    ? (forcedOverlayLayout ?? syncedOverlayLayout.value)
    : manualLayoutOverride.value
  return resolveVisualizerLayout(
    manual,
    props.layoutType,
    props.profileName,
    props.triggerStopL,
    props.triggerStopR,
  )
})

const isPsFamily = computed(() => {
  return visualType.value === 'ds4' || visualType.value === 'ds5' || visualType.value === 'dse' || visualType.value === 'ps'
})

const { t } = useI18n()

const LAYOUT_META = {
  auto: { key: 'layout.auto', statusColor: 'bg-(--cs-text-secondary)' },
  xbox: { key: 'layout.xbox', statusColor: 'bg-green-500' },
  'xbox-sym': { key: 'layout.xbox_sym', statusColor: 'bg-green-500' },
  switch: { key: 'layout.nintendo', statusColor: 'bg-red-500' },
  ds4: { key: 'layout.ds4', statusColor: 'bg-blue-500' },
  ds5: { key: 'layout.ds5', statusColor: 'bg-blue-500' },
  dse: { key: 'layout.dse', statusColor: 'bg-blue-500' },
  ps: { key: 'layout.playstation', statusColor: 'bg-blue-500' },
}

const layoutOptions = computed(() =>
  VISUALIZER_LAYOUT_OPTIONS.map((id) => ({
    id,
    name: t(LAYOUT_META[id].key),
    statusColor: LAYOUT_META[id].statusColor,
  }))
)

const layoutInfo = computed(() => {
  const meta = LAYOUT_META[visualType.value] || LAYOUT_META.xbox
  return { name: t(meta.key), statusColor: meta.statusColor }
})

const stopLPos = computed(() => {
  const v = props.triggerStopL ?? 0
  return v === 2 ? 7.5 : (v === 1 ? 0 : -7.5)
})

const stopRPos = computed(() => {
  const v = props.triggerStopR ?? 0
  return v === 2 ? 7.5 : (v === 1 ? 0 : -7.5)
})

const stopLText = computed(() => {
  const v = props.triggerStopL ?? 0
  return v === 2 ? t('layout.dse_stop_short') : (v === 1 ? t('layout.dse_stop_med') : t('layout.dse_stop_full'))
})

const stopRText = computed(() => {
  const v = props.triggerStopR ?? 0
  return v === 2 ? t('layout.dse_stop_short') : (v === 1 ? t('layout.dse_stop_med') : t('layout.dse_stop_full'))
})

// 根据手柄类型返回对应的 A/B/X/Y 按钮标签和位置
const faceButtons = computed(() => {
  if (visualType.value === 'xbox' || visualType.value === 'xbox-sym') {
    return [
      { key: 'y', label: 'Y', color: 'var(--cs-accent-orange)', x: 0, y: -22 },
      { key: 'b', label: 'B', color: 'var(--cs-accent-red)', x: 22, y: 0 },
      { key: 'a', label: 'A', color: 'var(--cs-accent-green)', x: 0, y: 22 },
      { key: 'x', label: 'X', color: 'var(--cs-accent-blue)', x: -22, y: 0 },
    ]
  } else {
    // Switch 布局的 A/B 和 X/Y 位置与 Xbox 相反
    return [
      { key: 'y', label: 'X', color: 'var(--cs-accent-blue)', x: 0, y: -22 },
      { key: 'b', label: 'A', color: 'var(--cs-accent-red)', x: 22, y: 0 },
      { key: 'a', label: 'B', color: 'var(--cs-accent-orange)', x: 0, y: 22 },
      { key: 'x', label: 'Y', color: 'var(--cs-accent-green)', x: -22, y: 0 },
    ]
  }
})

// triggerLH/triggerRH: fill height in px (0–22) for bottom-up fill inside the 60×22 trigger shape
const triggerLH = computed(() => (props.triggerL / 255) * 22)
const triggerRH = computed(() => (props.triggerR / 255) * 22)

const triggerLabels = computed(() => {
  if (visualType.value === 'switch') return { l: 'ZL', r: 'ZR' }
  return { l: 'LT', r: 'RT' }
})

// 按钮位掩码映射，必须与后端发送的 JSON 协议保持一致 (CM_BTN_*)
const BUTTON_MAP = {
  up: CM_BTN.UP, down: CM_BTN.DOWN, left: CM_BTN.LEFT, right: CM_BTN.RIGHT,
  start: CM_BTN.START, back: CM_BTN.BACK, l3: CM_BTN.L3, r3: CM_BTN.R3,
  lb: CM_BTN.LB, rb: CM_BTN.RB, guide: CM_BTN.GUIDE, touchpad: CM_BTN.TOUCHPAD,
  a: CM_BTN.A, b: CM_BTN.B, x: CM_BTN.X, y: CM_BTN.Y,
  mute: CM_BTN.MUTE,
  fn_left: CM_BTN.EXTRA_1,
  fn_right: CM_BTN.EXTRA_2,
  paddle_left: CM_BTN.PADDLE_1,
  paddle_right: CM_BTN.PADDLE_2,
}

// 检查某个按键是否被按下
function isPressed(btn) { return (props.buttons & BUTTON_MAP[btn]) !== 0 }
</script>

<style scoped>
.overlay-control-backplate {
  fill: var(--cm-gamepad-backplate-bg, rgba(var(--cs-card-rgb), 0.72));
  stroke: var(--cm-gamepad-backplate-stroke, var(--cs-viz-stroke));
  stroke-width: 1;
}
</style>
