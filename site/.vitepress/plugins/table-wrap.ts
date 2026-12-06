import type MarkdownIt from 'markdown-it'

// 表格外面包一层可横向滚动的容器:篇目表和对照表在手机上列多、字长,不能让它们撑破版心。
// 粘性表头也挂在这一层上(见 doc.css 的 .bf-table-wrap)。
export function tableWrapPlugin(md: MarkdownIt): void {
  md.renderer.rules.table_open = (tokens, idx, options, _env, self) =>
    '<div class="bf-table-wrap">' + self.renderToken(tokens, idx, options)
  md.renderer.rules.table_close = (tokens, idx, options, _env, self) =>
    self.renderToken(tokens, idx, options) + '</div>'
}
