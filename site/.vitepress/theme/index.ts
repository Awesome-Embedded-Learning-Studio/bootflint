import DefaultTheme from 'vitepress/theme'
import type { Theme } from 'vitepress'
import { h } from 'vue'
import ReadingProgress from './components/ReadingProgress.vue'
import BrandMark from './components/BrandMark.vue'
import PageMeta from './components/PageMeta.vue'
import BootChain from './components/BootChain.vue'
import LearningPath from './components/LearningPath.vue'
import './styles/tokens.css'
import './styles/base.css'
import './styles/doc.css'
import './styles/home.css'

// 默认主题当骨架,只在几个插槽里放自己的组件:
//   layout-top            阅读进度条
//   nav-bar-title-before  顶栏小标记
//   doc-before            标题上方的"版权页":册、编、读的是哪次提交、难度、语言、标签
//   home-hero-image       首页题头右栏:启动链(旅程第一章的五页),窄屏时排到文字下面
//   home-features-after   首页的学习路径和读法约定
// 设计语言和令牌见同目录的 README.md 与 styles/tokens.css。
export default {
  extends: DefaultTheme,
  Layout() {
    return h(DefaultTheme.Layout, null, {
      'layout-top': () => h(ReadingProgress),
      'nav-bar-title-before': () => h(BrandMark),
      'doc-before': () => h(PageMeta),
      'home-hero-image': () => h(BootChain),
      'home-features-after': () => h(LearningPath),
    })
  },
} satisfies Theme
