<template>
  <!-- 顶栏的小标记:两个并排的箭头,启动链一段一段往下走 -->
  <svg class="bf-mark" viewBox="0 0 24 24" width="22" height="22" aria-hidden="true">
    <rect x="1.75" y="1.75" width="20.5" height="20.5" rx="5" fill="none" stroke="var(--bf-line-strong)" stroke-width="1.5" />
    <path d="M6.5 7l5 5-5 5" fill="none" stroke="var(--bf-accent)" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" />
    <path d="M13 7l5 5-5 5" fill="none" stroke="var(--bf-text-3)" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" />
  </svg>
</template>

<style>
.bf-mark {
  display: block;
  margin-right: 10px;
  flex: none;
}
</style>
