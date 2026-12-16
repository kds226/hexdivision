# tools

## build_docs_latex.py

将 `docs/` 下的 Markdown 核心文档转换为 LaTeX 并编译为 PDF：

```bash
python tools/build_docs_latex.py
```

输入与输出：

| Markdown | PDF |
|---|---|
| `docs/requirements.md` | `docs/HD-SRS-001-requirements-v1.0.pdf` |
| `docs/design.md` | `docs/HD-HLD-001-design-v1.0.pdf` |
| `docs/test-report.md` | `docs/HD-STR-001-test-report-v1.0.pdf` |
| `docs/user-manual.md` | `docs/HD-UM-001-user-manual-v1.0.pdf` |

依赖：Python 3（`fitz`、`Pillow` 等，见脚本导入）、TeX Live（`xelatex` + `ctex`）。中间产物写在 `build/latex/`，不入库。

## 其他脚本

- `check_deploy_fog.py`：部署迷雾回归脚本，配合 `--deployfogtest` 使用。

## 约定

- 文档唯一来源是 `docs/*.md`；不手改 PDF。修改文档后重新运行脚本并提交 Markdown 与 PDF。
- 图片引用使用相对路径 `../assets/images/…` 或 `assets/images/…`，由脚本统一处理。
- 不提交 `build/`、`_work/`、教学材料与参考材料。
