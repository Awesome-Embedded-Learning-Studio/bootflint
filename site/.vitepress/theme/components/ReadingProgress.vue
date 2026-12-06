<script setup lang="ts">
import { onMounted, onUnmounted, ref } from 'vue'
import { useRoute } from 'vitepress'

// 顶端的阅读进度条。只表达"这篇读到哪了",首页不出。
const route = useRoute()
const progress = ref(0)

function update() {
  const el = document.documentElement
  const total = el.scrollHeight - el.clientHeight
  progress.value = total > 0 ? Math.min(1, Math.max(0, el.scrollTop / total)) : 0
}

onMounted(() => {
  update()
  window.addEventListener('scroll', update, { passive: true })
  window.addEventListener('resize', update)
})
onUnmounted(() => {
  window.removeEventListener('scroll', update)
  window.removeEventListener('resize', update)
})
</script>

<template>
  <div v-if="route.path !== '/'" class="bf-progress" aria-hidden="true">
    <div class="bf-progress__bar" :style="{ transform: `scaleX(${progress})` }" />
  </div>
</template>

<style>
.bf-progress {
  position: fixed;
  inset: 0 0 auto 0;
  height: 2px;
  z-index: 100;
  pointer-events: none;
}
.bf-progress__bar {
  height: 100%;
  background: var(--bf-accent-strong);
  transform-origin: 0 50%;
  transform: scaleX(0);
  will-change: transform;
}
</style>
