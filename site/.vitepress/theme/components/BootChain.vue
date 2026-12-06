<script setup lang="ts">
import { withBase } from 'vitepress'

// 首页的"启动链":旅程第一章的五页按启动顺序排成一条链,每一环都是一个真实入口。
// 文案取自 journey/index.md 对五页的介绍。
const stages = [
  { step: '01', title: '复位', caption: '硬件读了些什么才开始跑', link: '/journey/01-reset-and-uart/01-why' },
  { step: '02', title: '内存地图', caption: '栈和外设寄存器各在哪', link: '/journey/01-reset-and-uart/02-memory-map' },
  { step: '03', title: '向量表 · 启动代码', caption: '链接脚本与 startup.S', link: '/journey/01-reset-and-uart/03-vectors-and-startup' },
  { step: '04', title: '串口驱动', caption: '给固件一张嘴', link: '/journey/01-reset-and-uart/04-uart' },
  { step: '05', title: '点火', caption: 'QEMU 里跑起来，核对 8 个字节', link: '/journey/01-reset-and-uart/05-run' },
]
</script>

<template>
  <section class="bf-chain" aria-labelledby="bf-chain-title">
    <div class="bf-chain__head">
      <p id="bf-chain-title" class="bf-chain__eyebrow">旅程 · 第一章走这五步</p>
      <a class="bf-chain__all" :href="withBase('/journey/')">从第一页开始 →</a>
    </div>
    <ol class="bf-chain__list">
      <li v-for="(s, i) in stages" :key="s.step" class="bf-chain__item" :style="{ '--i': i }">
        <a class="bf-chain__link" :href="withBase(s.link)">
          <span class="bf-chain__step">{{ s.step }}</span>
          <span class="bf-chain__title">{{ s.title }}</span>
          <span class="bf-chain__caption">{{ s.caption }}</span>
        </a>
      </li>
    </ol>
  </section>
</template>

<style scoped>
.bf-chain {
  margin: 0 auto var(--bf-sp-10);
  max-width: var(--bf-content-width);
  padding: 0 24px;
}
.bf-chain__head {
  display: flex;
  justify-content: space-between;
  align-items: baseline;
  gap: 16px;
  margin-bottom: var(--bf-sp-3);
}
.bf-chain__eyebrow {
  margin: 0;
  font-size: var(--bf-text-xs);
  letter-spacing: var(--bf-tracking-label);
  color: var(--bf-text-3);
}
.bf-chain__all {
  font-size: var(--bf-text-sm);
  color: var(--bf-accent);
  text-decoration: none;
}
.bf-chain__all:hover {
  color: var(--bf-accent-hover);
  text-decoration: underline;
  text-underline-offset: 3px;
}
.bf-chain__list {
  display: grid;
  grid-template-columns: 1fr;
  margin: 0;
  padding: 0;
  list-style: none;
  border-top: 1px solid var(--bf-line);
  border-bottom: 1px solid var(--bf-line);
}
.bf-chain__item + .bf-chain__item {
  border-top: 1px solid var(--bf-line);
}
.bf-chain__link {
  position: relative;
  display: flex;
  flex-direction: column;
  gap: 6px;
  height: 100%;
  padding: 14px 16px 16px 18px;
  text-decoration: none;
  background: var(--bf-surface);
  border-left: 2px solid var(--bf-accent);
  transition: background-color var(--bf-dur) var(--bf-ease), border-color var(--bf-dur) var(--bf-ease);
}
.bf-chain__link:hover {
  background: var(--bf-bg-alt);
  border-left-color: var(--bf-accent-hover);
}
.bf-chain__link:focus-visible {
  outline: none;
  box-shadow: var(--bf-shadow-focus);
}
.bf-chain__step {
  font-family: var(--bf-font-mono);
  font-size: var(--bf-text-xs);
  letter-spacing: var(--bf-tracking-label);
  color: var(--bf-text-3);
}
.bf-chain__title {
  font-size: var(--bf-text-md);
  font-weight: 600;
  line-height: var(--bf-leading-snug);
  color: var(--bf-text-1);
}
.bf-chain__caption {
  font-size: var(--bf-text-sm);
  line-height: var(--bf-leading-snug);
  color: var(--bf-text-3);
}

/* 第一次出现时像启动一样一环一环点亮:只是按顺序出现,表达的是先后 */
@media (prefers-reduced-motion: no-preference) {
  .bf-chain__item {
    opacity: 0;
    animation: bf-chain-ignite 480ms var(--bf-ease) forwards;
    animation-delay: calc(120ms + var(--i) * 110ms);
  }
  @keyframes bf-chain-ignite {
    from {
      opacity: 0;
      transform: translateY(6px);
    }
    to {
      opacity: 1;
      transform: none;
    }
  }
}
@media (max-width: 640px) {
  .bf-chain {
    padding: 0 20px;
  }
}
</style>
