<script setup lang="ts">
import { computed } from 'vue'
import { useData, useRoute, withBase } from 'vitepress'
import { DIFFICULTY_LABEL, LANGUAGE_LABEL, findVolume, parsePlatform, useCatalog } from '../catalog'

// 标题上面那一行"版权页":这篇属于哪一册哪一编、读的是哪个上游的哪次提交、难度、语言、标签。
// 数据全部来自各篇 frontmatter 和目录结构,不另记一份。
const { frontmatter, theme } = useData()
const route = useRoute()
const catalog = useCatalog()

const fm = computed(() => (frontmatter.value ?? {}) as Record<string, any>)
const relativePath = computed(() => route.data.relativePath as string)
const volume = computed(() => findVolume(catalog, relativePath.value))
const isIndex = computed(() => relativePath.value.endsWith('index.md'))
const isCatalog = computed(() => relativePath.value === 'tutorials/index.md')
// 旅程本身就是顶层栏目,面包屑里不再重复"旅程 / 旅程"
const parent = computed(() =>
  volume.value?.key === 'journey' ? undefined : { href: '/tutorials/', text: '教程' },
)

// 从主题配置的侧栏里找当前页所在的编(含篇数),不用默认主题内部的 useSidebar。
// 页面链接由 relativePath 推出来,跟 sidebar.ts 生成链接的算法一样,服务端和客户端算出的值相同。
const pageLink = computed(() => {
  const rel = relativePath.value
  return '/' + rel.replace(/index\.md$/, '').replace(/\.md$/, '')
})
const group = computed(() => {
  const sidebar = theme.value.sidebar
  if (!sidebar || Array.isArray(sidebar)) return undefined
  const link = pageLink.value
  const key = Object.keys(sidebar)
    .filter(k => link.startsWith(k))
    .sort((a, b) => b.split('/').length - a.split('/').length)[0]
  if (!key) return undefined
  for (const item of sidebar[key]) {
    const hit = item.items?.some(child => child.link === link)
    if (hit) return item
  }
  return undefined
})

const siblings = computed(() => group.value?.items ?? [])
const position = computed(() => siblings.value.findIndex(i => i.link === pageLink.value))
// 侧栏的编名里带着篇数标记,面包屑里只要名字
const groupLabel = computed(() => (group.value?.text ?? '').replace(/<span class="bf-count"[^>]*>\d+<\/span>/, '').trim())

const platform = computed(() => parsePlatform(String(fm.value.platform ?? '')))
const commitUrl = computed(() => {
  const sha = platform.value.sha
  const prefix = volume.value?.upstream?.commitUrlPrefix
  return sha && prefix ? prefix + sha : undefined
})
const difficulty = computed(() => {
  const raw = fm.value.difficulty
  if (raw === undefined) return undefined
  return DIFFICULTY_LABEL[String(raw)] ?? String(raw)
})
const language = computed(() => {
  const raw = fm.value.language
  if (raw === undefined) return undefined
  return LANGUAGE_LABEL[String(raw)] ?? String(raw)
})
const tags = computed<string[]>(() => (Array.isArray(fm.value.tags) ? fm.value.tags.map(String) : []))
</script>

<template>
  <!-- 教程入口页没有册归属,只留一个隐藏标记,样式靠它认出这一页的册目表 -->
  <span v-if="isCatalog" class="bf-page-catalog" hidden></span>
  <div v-if="volume" class="bf-page-meta" :class="{ 'bf-page-meta--syllabus': isIndex }">
    <nav class="bf-crumbs" aria-label="位置">
      <template v-if="parent">
        <a :href="withBase(parent.href)">{{ parent.text }}</a>
        <span class="bf-crumbs__sep" aria-hidden="true">/</span>
      </template>
      <template v-if="!isIndex">
        <a :href="withBase(volume.link)">{{ volume.title }}</a>
        <span class="bf-crumbs__sep" aria-hidden="true">/</span>
        <span class="bf-crumbs__here" aria-current="true">{{ groupLabel }}</span>
      </template>
      <span v-else class="bf-crumbs__here" aria-current="true">{{ volume.title }}</span>
    </nav>

    <div class="bf-facts">
      <dl class="bf-facts__list">
        <div v-if="platform.name" class="bf-facts__item">
          <dt>{{ platform.sha ? '读的是' : '平台' }}</dt>
          <dd>
            <template v-if="commitUrl">
              <a class="bf-facts__commit" :href="commitUrl" target="_blank" rel="noopener" :title="`到上游仓库看这次提交：${platform.sha}`">
                {{ platform.name }} <code>{{ platform.sha!.slice(0, 12) }}</code>
                <svg class="bf-facts__ext" viewBox="0 0 12 12" width="11" height="11" aria-hidden="true"><path d="M4 2h6v6M10 2 3 9" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linecap="round" stroke-linejoin="round" /></svg>
              </a>
            </template>
            <template v-else>
              <span>{{ platform.name }}</span>
              <code v-if="platform.sha" class="bf-facts__sha">{{ platform.sha.slice(0, 12) }}</code>
            </template>
          </dd>
        </div>
        <div v-if="difficulty" class="bf-facts__item">
          <dt>难度</dt>
          <dd>{{ difficulty }}</dd>
        </div>
        <div v-if="language" class="bf-facts__item">
          <dt>语言</dt>
          <dd>{{ language }}</dd>
        </div>
        <div v-if="isIndex" class="bf-facts__item">
          <dt>体量</dt>
          <dd>{{ volume.chapters }} {{ volume.unit }}<template v-if="volume.parts > 1"> · {{ volume.parts }} 编</template></dd>
        </div>
        <div v-else-if="position >= 0" class="bf-facts__item">
          <dt>位置</dt>
          <dd>本编第 {{ position + 1 }} 篇，共 {{ siblings.length }} 篇</dd>
        </div>
      </dl>
      <ul v-if="tags.length" class="bf-facts__tags" aria-label="标签">
        <li v-for="tag in tags" :key="tag">{{ tag }}</li>
      </ul>
    </div>
  </div>
</template>

<style>
.bf-page-meta {
  margin-bottom: 28px;
  padding-bottom: 16px;
  border-bottom: 1px solid var(--bf-line);
  font-size: var(--bf-text-sm);
  line-height: var(--bf-leading-snug);
}
.bf-crumbs {
  display: flex;
  flex-wrap: wrap;
  gap: 0 8px;
  align-items: baseline;
  color: var(--bf-text-3);
}
.bf-crumbs a {
  color: var(--bf-text-2);
  text-decoration: underline;
  text-decoration-color: var(--bf-line-strong);
  text-underline-offset: 3px;
  transition: color var(--bf-dur) var(--bf-ease), text-decoration-color var(--bf-dur) var(--bf-ease);
}
.bf-crumbs a:hover {
  color: var(--bf-accent);
  text-decoration-color: var(--bf-accent);
}
.bf-crumbs__sep {
  color: var(--bf-line-strong);
}
.bf-crumbs__here {
  color: var(--bf-text-2);
}
.bf-facts {
  display: flex;
  flex-wrap: wrap;
  gap: 8px 24px;
  align-items: center;
  margin-top: 10px;
}
.bf-facts__list {
  display: flex;
  flex-wrap: wrap;
  gap: 8px 24px;
  margin: 0;
}
.bf-facts__item {
  display: flex;
  gap: 8px;
  align-items: baseline;
}
.bf-facts__item dt {
  color: var(--bf-text-3);
  font-size: var(--bf-text-xs);
  letter-spacing: var(--bf-tracking-label);
}
.bf-facts__item dd {
  margin: 0;
  color: var(--bf-text-1);
  font-weight: 500;
}
/* 提交号是这一行里最该被点的一格:橘色文字链,悬停露出完整哈希的提示 */
.bf-facts__commit {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  color: var(--bf-accent);
  text-decoration: none;
  border-bottom: 1px solid var(--bf-accent);
  transition: color var(--bf-dur) var(--bf-ease);
}
.bf-facts__commit:hover {
  color: var(--bf-accent-hover);
}
.bf-facts__commit code {
  padding: 1px 6px;
  font-family: var(--bf-font-mono);
  font-size: 12px;
  font-weight: 500;
  color: inherit;
  background: var(--bf-accent-soft);
  border-radius: var(--bf-radius-sm);
}
.bf-facts__ext {
  flex: none;
  margin-top: 1px;
}
.bf-facts__sha {
  margin-left: 6px;
  padding: 1px 6px;
  font-family: var(--bf-font-mono);
  font-size: 12px;
  color: var(--bf-text-2);
  background: var(--bf-surface-2);
  border: 1px solid var(--bf-line);
  border-radius: var(--bf-radius-sm);
}
.bf-facts__tags {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
  margin: 0;
  padding: 0;
  list-style: none;
}
.bf-facts__tags li {
  font-family: var(--bf-font-mono);
  font-size: 12px;
  color: var(--bf-text-3);
}
.bf-facts__tags li + li::before {
  content: '·';
  margin-right: 6px;
  color: var(--bf-line-strong);
}
@media (max-width: 640px) {
  .bf-page-meta {
    margin-bottom: 20px;
    padding-bottom: 12px;
  }
  /* 手机上首屏寸土寸金:标签和顶层的"教程"那一格收起来,只留册和编 */
  .bf-facts__tags,
  .bf-crumbs > a:first-child,
  .bf-crumbs > .bf-crumbs__sep:first-of-type {
    display: none;
  }
}
</style>
