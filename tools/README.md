# tools

仓库内的辅助脚本，不属于产品代码，不参与构建。

## build_docs_latex.py

把 `docs/` 下的四份 Markdown 交付文档排成 LaTeX 并编译 PDF，版式与提交版一致：

- 封面、目录、宋体正文 + 黑体标题、页脚页码；
- 表格用 `longtable`，图片优先取 `assets/tikz/` 下的同名矢量 PDF，缺失时回退到 `assets/images/` 的 PNG；
- 输出覆盖 `docs/HD-SRS-001-requirements-v0.3.pdf`、`docs/HD-HLD-001-design-v0.2.pdf`、
  `docs/HD-DLD-001-detailed-design-v0.2.pdf`、`docs/HD-STR-001-test-report-v0.2.pdf`。

依赖：Python 3.10+、PyMuPDF（`fitz`）、Pillow、TeX Live（`xelatex` 与 `ctex`、`longtable`、
`zhnumber`、`listings` 等宏包）。

用法：

```bash
python tools/build_docs_latex.py
```

中间产物在 `build/latex/`。修改文档版本号或文件名时，同步修改脚本顶部的 `DOCUMENTS` 列表。

## 约定

- 文档里的图片路径写成 `../assets/images/fig-*.png`；构建时自动映射到 `assets/tikz/fig-*.pdf`（若存在）。
- 表格前不要手动写「表 x-y」题注，脚本按章节自动编号；图注保留在 Markdown 中（形如 `图 3-1　…`）。
- 脚本只读取 Markdown，不回写源文件；冲突时以 Markdown 为准。
