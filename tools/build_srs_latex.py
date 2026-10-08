# -*- coding: utf-8 -*-
"""由 docs/requirements.md 生成 LaTeX 并编译 PDF。

要点：
  中文 ctexart + xelatex，宋体正文 / 黑体标题，A4，正式版式。
  标题编号沿用 Markdown 里手写的编号（secnumdepth=0），避免双重编号。
  图用 TikZ 编译出的矢量 PDF，图注手工给出，不用 LaTeX 自动编号。
  表格用 longtable，列宽按各列平均字数分配，可跨页。
"""
import os
import re
import subprocess
import sys

import fitz

sys.stdout.reconfigure(encoding="utf-8")
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(REPO, "docs", "requirements.md")
BUILD = os.path.join(REPO, "build")
TEX = os.path.join(BUILD, "srs.tex")
OUT_PDF = os.path.join(REPO, "docs", "HD-SRS-001-requirements-v0.1.pdf")
TEXTWIDTH_CM = 21.0 - 3.17 * 2

ESC = [("\\", r"\textbackslash{}"), ("&", r"\&"), ("%", r"\%"), ("$", r"\$"),
       ("#", r"\#"), ("_", r"\_"), ("{", r"\{"), ("}", r"\}"),
       ("~", r"\textasciitilde{}"), ("^", r"\textasciicircum{}")]


def esc(s):
    for a, b in ESC:
        s = s.replace(a, b)
    return s


INLINE = re.compile(r"(\*\*.+?\*\*|`[^`]+`)")


def inline(s):
    out = []
    for part in INLINE.split(s):
        if not part:
            continue
        if part.startswith("**") and part.endswith("**"):
            out.append(r"\textbf{" + esc(part[2:-2]) + "}")
        elif part.startswith("`") and part.endswith("`"):
            out.append(r"\texttt{" + esc(part[1:-1]) + "}")
        else:
            out.append(esc(part))
    return "".join(out)


def colwidths(rows, ncol):
    """按各列平均字数分配宽度权重。"""
    w = []
    for j in range(ncol):
        lens = [len(r[j]) for r in rows if j < len(r)]
        w.append(max(1.0, min(6.0, (sum(lens) / len(lens)) if lens else 1.0)))
    s = sum(w)
    return [TEXTWIDTH_CM * x / s for x in w]


lines = open(SRC, encoding="utf-8-sig").read().split("\n")
body = []
i = 0
skipped_meta = False
tab_seq = {}
cur_sec = ""

while i < len(lines):
    ln = lines[i]
    s = ln.strip()

    # 文档元信息表（封面已含）
    if s.startswith("| 项 | 内容 |") and not skipped_meta:
        while i < len(lines) and lines[i].strip().startswith("|"):
            i += 1
        skipped_meta = True
        continue

    # 图片
    m = re.match(r"^!\[(.*?)\]\((.*?)\)$", s)
    if m:
        rel = m.group(2).replace("../", "")
        png = os.path.join(REPO, rel.replace("/", os.sep))
        if os.path.exists(png):
            from PIL import Image
            with Image.open(png) as im:
                pw, ph = im.size
            wcm0 = pw / 300 * 2.54
            hcm0 = ph / 300 * 2.54
            scale = min(TEXTWIDTH_CM / wcm0, 21.0 / hcm0)
            body.append(r"\begin{center}")
            body.append(r"\includegraphics[width=%.2fcm]{%s}" % (wcm0 * scale,
                                                                 os.path.relpath(png, BUILD).replace("\\", "/")))
            body.append(r"\end{center}")
        else:
            print("!! 缺图:", png)
        i += 1
        continue

    # 图注
    if re.match(r"^图\s*\d+-\d+", s):
        body.append(r"\begin{center}\small " + inline(s) + r"\end{center}")
        body.append(r"\vspace{6pt}")
        i += 1
        continue

    # 标题
    m = re.match(r"^(#{1,4})\s+(.*)$", s)
    if m:
        lvl, txt = len(m.group(1)), m.group(2).strip()
        if lvl == 1:
            i += 1
            continue
        cur_sec = txt
        if lvl == 2:
            body.append(r"\section{" + inline(txt) + "}")
        elif lvl == 3:
            body.append(r"\subsection{" + inline(txt) + "}")
        else:
            body.append(r"\subsubsection*{" + inline(txt) + "}")
        i += 1
        continue

    # 表格
    if s.startswith("|"):
        header = [c.strip() for c in s.strip("|").split("|")]
        i += 1
        if i < len(lines) and set(lines[i].strip()) <= set("|-: "):
            i += 1
        rows = []
        while i < len(lines) and lines[i].strip().startswith("|"):
            rows.append([c.strip() for c in lines[i].strip().strip("|").split("|")])
            i += 1
        ncol = len(header)
        n = tab_seq.get(cur_sec, 0) + 1
        tab_seq[cur_sec] = n
        ch = re.match(r"^(\d+)", cur_sec)
        chap = ch.group(1) if ch else "0"
        widths = colwidths(rows + [header], ncol)
        spec = "".join("p{%.2fcm}" % w for w in widths)
        body.append(r"\begin{center}\small 表 %s-%d　%s\end{center}" % (chap, n, inline(cur_sec)))
        body.append(r"\begin{longtable}{" + spec + "}")
        body.append(r"\hline")
        body.append(" & ".join(r"\textbf{" + inline(h) + "}" for h in header) + r" \\ \hline")
        body.append(r"\endfirsthead")
        body.append(r"\hline")
        body.append(" & ".join(r"\textbf{" + inline(h) + "}" for h in header) + r" \\ \hline")
        body.append(r"\endhead")
        for r in rows:
            cells = [inline(c) for c in (r + [""] * ncol)[:ncol]]
            body.append(" & ".join(cells) + r" \\ \hline")
        body.append(r"\end{longtable}")
        body.append(r"\vspace{4pt}")
        continue

    # 列表
    if s.startswith("- "):
        items = []
        while i < len(lines) and lines[i].strip().startswith("- "):
            items.append(lines[i].strip()[2:])
            i += 1
        body.append(r"\begin{itemize}[leftmargin=2em,itemsep=1pt,topsep=2pt]")
        for it in items:
            body.append(r"\item " + inline(it))
        body.append(r"\end{itemize}")
        continue
    m = re.match(r"^(\d+)\.\s+(.*)$", s)
    if m:
        items = []
        while i < len(lines):
            mm = re.match(r"^\d+\.\s+(.*)$", lines[i].strip())
            if not mm:
                break
            items.append(mm.group(1))
            i += 1
        body.append(r"\begin{enumerate}[leftmargin=2em,itemsep=1pt,topsep=2pt]")
        for it in items:
            body.append(r"\item " + inline(it))
        body.append(r"\end{enumerate}")
        continue

    if s in ("", "---"):
        i += 1
        continue

    body.append(inline(s))
    body.append("")
    i += 1

COVER = r"""
\begin{titlepage}
\linespread{1.0}\selectfont
\centering
\vspace*{0.9cm}
{\heiti\zihao{2} 国防科技大学}\\[0.4cm]
{\heiti\zihao{4} 智能科学学院}\\[0.4cm]
{\zihao{4} 《软件技术基础》课程实践项目}\\[1.0cm]
\rule{\textwidth}{1.2pt}\\[1.0cm]
{\heiti\zihao{1} 软件需求规格说明书}\\[0.8cm]
{\heiti\zihao{3} 可视化兵力部署与推演模拟系统}\\[1.0cm]
\rule{\textwidth}{1.2pt}\\[1.8cm]
{\zihao{4}
\renewcommand{\arraystretch}{1.5}
\begin{tabular}{r@{\quad}l}
文档编号 & HD-SRS-001 \\
文档版本 & v0.1 \\
文档状态 & 草稿 \\
项目代号 & HD \\
课程名称 & 软件技术基础 \\
指导教员 & 庄东晔 \\
小组名称 & 第 \underline{\hspace{1.2em}} 组 \\
组长姓名 & 邝代盛（202405734048） \\
组员名单 & 朱昊天　刘泽霖　胡日升 \\
编写日期 & 2026 年 10 月 8 日 \\
\end{tabular}}\\[1.8cm]
{\zihao{4} 二〇二六年十月}
\vfill
\end{titlepage}
"""


PRE = r"""\documentclass[UTF8,a4paper,12pt]{ctexart}
\usepackage{geometry}
\geometry{top=2.54cm,bottom=2.54cm,left=3.17cm,right=3.17cm}
\usepackage{graphicx}
\usepackage{longtable}
\usepackage{array}
\usepackage{fancyhdr}
\usepackage{titlesec}
\usepackage{enumitem}
\usepackage{zhnumber}
\usepackage[hidelinks]{hyperref}

\setCJKmainfont{SimSun}[BoldFont=SimHei]
\setCJKfamilyfont{zhhei}{SimHei}
\setmainfont{Times New Roman}

\setcounter{secnumdepth}{0}
\setcounter{tocdepth}{2}
\titleformat{\section}{\heiti\zihao{3}}{\thesection}{0.4em}{}
\titlespacing{\section}{0pt}{14pt}{8pt}
\titleformat{\subsection}{\heiti\zihao{4}}{\thesubsection}{0.4em}{}
\titlespacing{\subsection}{0pt}{10pt}{6pt}

\linespread{1.4}
\pagestyle{fancy}
\fancyhf{}
\cfoot{\thepage}
\renewcommand{\headrulewidth}{0pt}
\setlength{\parindent}{2em}
\renewcommand{\arraystretch}{1.25}

\begin{document}
"""

os.makedirs(BUILD, exist_ok=True)
tex = (PRE + COVER +
       "\\tableofcontents\n\\newpage\n\\section*{}\n" +
       "\n".join(body) + "\n\\end{document}\n")
open(TEX, "w", encoding="utf-8", newline="\n").write(tex)
print("已生成", TEX, len(tex.splitlines()), "行")

os.chdir(BUILD)
for run in (1, 2):
    p = subprocess.run(["xelatex", "-interaction=nonstopmode", "-halt-on-error", "srs.tex"],
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    if p.returncode != 0:
        errs = [l for l in (p.stdout or "").split("\n") if l.startswith("!")]
        print("编译失败:", errs[:5])
        sys.exit(1)
    print(f"第 {run} 遍编译通过")

import shutil
shutil.copy(os.path.join(BUILD, "srs.pdf"), OUT_PDF)
d = fitz.open(OUT_PDF)
print("PDF:", OUT_PDF, d.page_count, "页", round(os.path.getsize(OUT_PDF) / 1024), "KB")
d.close()
