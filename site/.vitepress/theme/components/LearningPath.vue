<script setup lang="ts">
import { computed } from 'vue'
import { withBase } from 'vitepress'
import { useCatalog } from '../catalog'

// 学习路径:主干(旅程 → 总纲)分出三条线(RTOS、U-Boot、GRUB),线上每一站是一册。
// 分法和篇数都来自目录,文案取自各册第一页。
const catalog = useCatalog()
const trunk = computed(() => catalog.volumes.filter(v => v.lane === 'trunk'))
const lanes = computed(() =>
  catalog.lanes
    .filter(l => l.key !== 'trunk')
    .map(l => ({ ...l, volumes: catalog.volumes.filter(v => v.lane === l.key) })),
)
// 第一条线站数最多,单独占左列;其余的线在右列上下排
const mainLane = computed(() => lanes.value[0])
const sideLanes = computed(() => lanes.value.slice(1))

function counts(v: { chapters: number; parts: number; unit: string }) {
  return v.parts > 1 ? `${v.chapters} ${v.unit} · ${v.parts} 编` : `${v.chapters} ${v.unit}`
}

const guide = [
  {
    n: '01',
    title: '每篇都交代读的是哪次提交',
    body: '正文里的行号都对着那次提交，篇首点提交号能跳到上游仓库。',
  },
  {
    n: '02',
    title: '顺着读，或者挑一编看',
    body: '按编读下去是一条完整的线，从目录挑某一编单独看也行。',
  },
  {
    n: '03',
    title: '手边要备的东西',
    body: '一份上游仓库的工作副本，加一个能跑 grep 的终端。旅程那一章另要 arm-none-eabi-gcc、CMake 和 QEMU。',
  },
]
</script>

<template>
  <div class="bf-home-sections">
    <section class="bf-path" aria-labelledby="bf-path-title">
      <header class="bf-section-head bf-section-head--row">
        <div>
          <p class="bf-eyebrow">学习路径</p>
          <h2 id="bf-path-title" class="bf-section-title">先动手，再沿启动链读源码</h2>
        </div>
        <a class="bf-section-more" :href="withBase('/tutorials/')">六册的入口 →</a>
      </header>

      <ol class="bf-path__trunk">
        <li v-for="v in trunk" :key="v.key" class="bf-stop bf-stop--trunk">
          <a class="bf-stop__link" :href="withBase(v.link)">
            <span class="bf-stop__meta">{{ counts(v) }}</span>
            <span class="bf-stop__title">{{ v.title }}</span>
            <span class="bf-stop__blurb">{{ v.blurb }}</span>
          </a>
        </li>
      </ol>

      <div class="bf-path__fork" aria-hidden="true"></div>

      <div class="bf-path__lanes">
        <section v-if="mainLane" class="bf-lane bf-lane--main" :aria-label="mainLane.title">
          <header class="bf-lane__head">
            <h3 class="bf-lane__title">{{ mainLane.title }}</h3>
            <p class="bf-lane__desc">{{ mainLane.description }}</p>
          </header>
          <ol class="bf-lane__stops">
            <li v-for="v in mainLane.volumes" :key="v.key" class="bf-stop">
              <a class="bf-stop__link" :href="withBase(v.link)">
                <span class="bf-stop__meta">
                  {{ counts(v) }}<template v-if="v.upstream"> · 读的是 {{ v.upstream.name }}</template>
                </span>
                <span class="bf-stop__title">{{ v.title }}</span>
                <span class="bf-stop__blurb">{{ v.blurb }}</span>
              </a>
            </li>
          </ol>
        </section>
        <section v-for="lane in sideLanes" :key="lane.key" class="bf-lane" :aria-label="lane.title">
          <header class="bf-lane__head">
            <h3 class="bf-lane__title">{{ lane.title }}</h3>
            <p class="bf-lane__desc">{{ lane.description }}</p>
          </header>
          <ol class="bf-lane__stops">
            <li v-for="v in lane.volumes" :key="v.key" class="bf-stop">
              <a class="bf-stop__link" :href="withBase(v.link)">
                <span class="bf-stop__meta">
                  {{ counts(v) }}<template v-if="v.upstream"> · 读的是 {{ v.upstream.name }}</template>
                </span>
                <span class="bf-stop__title">{{ v.title }}</span>
                <span class="bf-stop__blurb">{{ v.blurb }}</span>
              </a>
            </li>
          </ol>
        </section>
      </div>
    </section>

    <section class="bf-guide" aria-labelledby="bf-guide-title">
      <header class="bf-section-head">
        <p class="bf-eyebrow">读法约定</p>
        <h2 id="bf-guide-title" class="bf-section-title">读之前，先知道这三件事</h2>
      </header>
      <ol class="bf-guide__list">
        <li v-for="g in guide" :key="g.n" class="bf-guide__item">
          <span class="bf-guide__n">{{ g.n }}</span>
          <h3 class="bf-guide__title">{{ g.title }}</h3>
          <p class="bf-guide__body">{{ g.body }}</p>
        </li>
      </ol>
    </section>
  </div>
</template>

<style scoped>
.bf-home-sections {
  max-width: var(--bf-content-width);
  margin: 0 auto;
  padding: 0 24px 56px;
}

/* 小节头 */
.bf-section-head {
  margin: 0 0 var(--bf-sp-5);
  padding-top: var(--bf-sp-10);
  border-top: 1px solid var(--bf-line);
}
.bf-section-head--row {
  display: flex;
  justify-content: space-between;
  align-items: flex-end;
  gap: 24px;
}
.bf-eyebrow {
  margin: 0 0 6px;
  font-size: var(--bf-text-xs);
  letter-spacing: var(--bf-tracking-label);
  color: var(--bf-accent);
}
.bf-section-title {
  margin: 0;
  font-family: var(--bf-font-serif);
  font-size: var(--bf-text-2xl);
  font-weight: 600;
  line-height: var(--bf-leading-tight);
  color: var(--bf-text-1);
}
.bf-section-more {
  flex: none;
  font-size: var(--bf-text-sm);
  color: var(--bf-accent);
  text-decoration: none;
}
.bf-section-more:hover {
  text-decoration: underline;
  text-underline-offset: 3px;
}

/* 站点 */
.bf-stop__link {
  position: relative;
  display: flex;
  flex-direction: column;
  gap: 6px;
  height: 100%;
  padding: 16px 20px 18px;
  text-decoration: none;
  background: var(--bf-surface);
  border: 1px solid var(--bf-line);
  border-radius: var(--bf-radius-md);
  transition: border-color var(--bf-dur) var(--bf-ease), background-color var(--bf-dur) var(--bf-ease);
}
.bf-stop__link:hover {
  border-color: var(--bf-accent);
  background: var(--bf-bg-alt);
}
.bf-stop__link:focus-visible {
  outline: none;
  box-shadow: var(--bf-shadow-focus);
}
.bf-stop__meta {
  font-family: var(--bf-font-mono);
  font-size: 12px;
  letter-spacing: 0.02em;
  color: var(--bf-text-3);
}
.bf-stop__title {
  font-size: var(--bf-text-base);
  font-weight: 600;
  line-height: var(--bf-leading-snug);
  color: var(--bf-text-1);
}
.bf-stop__blurb {
  font-size: var(--bf-text-sm);
  line-height: var(--bf-leading-body);
  color: var(--bf-text-2);
}

/* 主干:旅程 → 总纲 */
.bf-path__trunk {
  position: relative;
  display: grid;
  grid-template-columns: 1fr 1fr;
  align-items: stretch;
  gap: 12px;
  margin: 0;
  padding: 0;
  list-style: none;
}
.bf-stop--trunk .bf-stop__link {
  border-left: 3px solid var(--bf-accent);
}
.bf-stop--trunk .bf-stop__title {
  font-size: var(--bf-text-lg);
}
/* 两站之间画一个箭头:先动手(旅程),再读总纲 */
.bf-path__trunk::after {
  content: '→';
  position: absolute;
  left: 50%;
  top: 50%;
  display: grid;
  place-items: center;
  width: 28px;
  height: 28px;
  margin: -14px 0 0 -14px;
  font-size: 16px;
  line-height: 1;
  color: var(--bf-accent);
  background: var(--bf-bg);
  border: 1px solid var(--bf-line-strong);
  border-radius: 50%;
}

/* 分叉:从总纲那一站的底边中点(约在 75% 处)垂下来一根,横向走到左边那条线的起点;
 * 右列出线的起点在横线下面,各自再垂一小段下来,落点都点一个小圆点 */
.bf-path__fork {
  position: relative;
  height: 20px;
  width: 75%;
  border-bottom: 1px solid var(--bf-line-strong);
}
.bf-path__fork::before {
  content: '';
  position: absolute;
  right: 0;
  top: 0;
  height: 100%;
  width: 1px;
  background: var(--bf-line-strong);
}

/* 三条线:站多的那条占左列,其余在右列上下排 */
.bf-path__lanes {
  display: grid;
  grid-template-columns: 1fr 1fr;
  column-gap: 12px;
  row-gap: 28px;
  padding-top: 16px;
}
.bf-lane {
  position: relative;
}
.bf-lane--main {
  grid-column: 1;
  grid-row: 1 / span 2;
}
.bf-lane:not(.bf-lane--main) {
  grid-column: 2;
}
.bf-lane::before {
  content: '';
  position: absolute;
  left: 0;
  top: -16px;
  width: 1px;
  height: 16px;
  background: var(--bf-line-strong);
}
.bf-lane::after {
  content: '';
  position: absolute;
  left: -3px;
  top: -4px;
  width: 6px;
  height: 6px;
  border-radius: 50%;
  background: var(--bf-accent);
}
.bf-lane__head {
  margin: 0 0 var(--bf-sp-3);
  padding: 0 4px;
}
.bf-lane__title {
  margin: 0 0 4px;
  font-family: var(--bf-font-mono);
  font-size: 12px;
  font-weight: 600;
  letter-spacing: var(--bf-tracking-label);
  color: var(--bf-accent);
}
.bf-lane__desc {
  margin: 0;
  font-size: var(--bf-text-sm);
  line-height: var(--bf-leading-snug);
  color: var(--bf-text-3);
}
.bf-lane__stops {
  display: flex;
  flex-direction: column;
  gap: 10px;
  margin: 0;
  padding: 0;
  list-style: none;
}
.bf-lane__stops .bf-stop__link {
  padding: 14px 18px 16px;
}
.bf-lane__stops .bf-stop__link::after {
  content: '';
  position: absolute;
  left: 18px;
  right: 18px;
  bottom: 8px;
  height: 1px;
  background: var(--bf-accent);
  opacity: 0;
  transition: opacity var(--bf-dur) var(--bf-ease);
}
.bf-lane__stops .bf-stop__link:hover::after {
  opacity: 1;
}

/* 读法约定 */
.bf-guide__list {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 0;
  margin: 0;
  padding: 0;
  list-style: none;
  border-top: 1px solid var(--bf-line);
}
.bf-guide__item {
  position: relative;
  padding: 20px 24px 4px 0;
}
.bf-guide__item + .bf-guide__item {
  padding-left: 24px;
  border-left: 1px solid var(--bf-line);
}
.bf-guide__n {
  display: block;
  margin-bottom: 8px;
  font-family: var(--bf-font-mono);
  font-size: 12px;
  letter-spacing: var(--bf-tracking-label);
  color: var(--bf-accent);
}
.bf-guide__title {
  margin: 0 0 6px;
  font-size: var(--bf-text-base);
  font-weight: 600;
  color: var(--bf-text-1);
}
.bf-guide__body {
  margin: 0;
  font-size: var(--bf-text-sm);
  line-height: var(--bf-leading-body);
  color: var(--bf-text-2);
}

@media (max-width: 960px) {
  .bf-path__trunk {
    grid-template-columns: 1fr;
    gap: 10px;
  }
  /* 竖排时上下相接本身就有先后,箭头不出 */
  .bf-path__trunk::after {
    display: none;
  }
  .bf-path__fork {
    display: none;
  }
  .bf-path__lanes {
    grid-template-columns: 1fr;
    row-gap: 24px;
    padding-top: 0;
  }
  .bf-lane--main,
  .bf-lane:not(.bf-lane--main) {
    grid-column: 1;
    grid-row: auto;
  }
  .bf-lane::before,
  .bf-lane::after {
    display: none;
  }
  .bf-lane {
    padding-left: 18px;
    border-left: 2px solid var(--bf-line-strong);
  }
  .bf-guide__list {
    grid-template-columns: 1fr;
  }
  .bf-guide__item {
    padding: 18px 0 18px 52px;
  }
  .bf-guide__item + .bf-guide__item {
    padding-left: 52px;
    border-left: none;
    border-top: 1px solid var(--bf-line);
  }
  .bf-guide__n {
    position: absolute;
    left: 0;
    top: 20px;
    margin: 0;
  }
}
@media (max-width: 640px) {
  .bf-home-sections {
    padding: 0 20px 40px;
  }
  .bf-section-head--row {
    flex-direction: column;
    align-items: flex-start;
    gap: 8px;
  }
  .bf-section-title {
    font-size: 24px;
  }
}
</style>
