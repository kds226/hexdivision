# -*- coding: utf-8 -*-
"""由 docs/*.md 生成 v1.0 交付文档的 LaTeX 并编译 PDF。

与仓库旧版 PDF 保持同一版式：ctexart + xelatex，封面、目录、宋体正文/黑体标题、
longtable 表格、assets/tikz 下的矢量插图。

依赖：
  - Python 3.10+，PyMuPDF（fitz）、Pillow
  - TeX Live（xelatex + ctex + zhnumber + listings 等宏包）

用法：
  python tools/build_docs_latex.py

输出：
  build/latex/*.tex 与 docs/HD-*-v*.pdf（覆盖同名 PDF）
"""
import os
import re
import shutil
import subprocess
import sys

import fitz

sys.stdout.reconfigure(encoding="utf-8")

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCS = os.path.join(REPO, "docs")
BUILD = os.path.join(REPO, "build", "latex")
TEXTWIDTH_CM = 21.0 - 3.17 * 2
BT = chr(96)

DOCUMENTS = [
    dict(src="project-plan.md", out="HD-PLAN-001-project-plan-v1.0.pdf",
         title="项目计划与可行性报告", no="HD-PLAN-001", ver="v1.0"),
    dict(src="requirements.md", out="HD-SRS-001-requirements-v1.0.pdf",
         title="软件需求规格说明书", no="HD-SRS-001", ver="v1.0"),
    dict(src="design.md", out="HD-HLD-001-design-v1.0.pdf",
         title="概要设计说明书", no="HD-HLD-001", ver="v1.0"),
    dict(src="detailed-design.md", out="HD-DLD-001-detailed-design-v1.0.pdf",
         title="详细设计说明书", no="HD-DLD-001", ver="v1.0"),
    dict(src="test-report.md", out="HD-STR-001-test-report-v1.0.pdf",
         title="测试报告", no="HD-STR-001", ver="v1.0"),
    dict(src="user-manual.md", out="HD-UM-001-user-manual-v1.0.pdf",
         title="用户操作手册", no="HD-UM-001", ver="v1.0"),
    dict(src="project-summary.md", out="HD-SUM-001-project-summary-v1.0.pdf",
         title="项目总结与验收自评", no="HD-SUM-001", ver="v1.0"),
    dict(src="course-compliance.md", out="HD-COMP-001-course-compliance-v1.0.pdf",
         title="课程要求与知识点符合性核查", no="HD-COMP-001", ver="v1.0"),
    dict(src="records.md", out="HD-REC-001-records-v1.0.pdf",
         title="项目过程记录", no="HD-REC-001", ver="v1.0"),
]

ESC = [("\\", r"\textbackslash{}"), ("&", r"\&"), ("%", r"\%"), ("$", r"\$"),
       ("#", r"\#"), ("_", r"\_"), ("{", r"\{"), ("}", r"\}"),
       ("~", r"\textasciitilde{}"), ("^", r"\textasciicircum{}")]
SYM = {"→": r"\ensuremath{\rightarrow}", "←": r"\ensuremath{\leftarrow}",
       "⇄": r"\ensuremath{\rightleftarrows}", "√": r"\ensuremath{\surd}",
       "×": r"\ensuremath{\times}", "°": r"\ensuremath{^\circ}",
       "±": r"\ensuremath{\pm}", "²": r"\ensuremath{^2}",
       "≥": r"\ensuremath{\geq}", "≤": r"\ensuremath{\leq}",
       "≠": r"\ensuremath{\neq}", "≈": r"\ensuremath{\approx}",
       "∞": r"\ensuremath{\infty}", "①": "(1)", "②": "(2)", "③": "(3)",
       "④": "(4)", "⑤": "(5)", "—": "——",
       "−": r"\ensuremath{-}", "–": "--", "∈": r"\ensuremath{\in}",
       "…": r"\ldots{}", "≈": r"\ensuremath{\approx}", "≤": r"\ensuremath{\leq}",
       "≥": r"\ensuremath{\geq}", "≠": r"\ensuremath{\neq}"}

INLINE = re.compile(r"(\*\*.+?\*\*|" + BT + r"[^" + BT + r"]+" + BT + r"|\[[^\]]+\]\([^)]+\))")


def esc(text):
    # 先转义 LaTeX 特殊字符，再替换符号为 LaTeX 命令；顺序反了会把插入的反斜杠/花括号再次转义
    for a, b in ESC:
        text = text.replace(a, b)
    for a, b in SYM.items():
        text = text.replace(a, b)
    return text


LONGTOK = re.compile(r"[A-Za-z0-9_:/.,()-]{14,}")


def soften(t):
    def repl(m):
        w = m.group(0)
        return re.sub(r"([/:_.\-,()])", r"\1\\allowbreak{}", w)
    return LONGTOK.sub(repl, t)


def inline(text):
    out = []
    for part in INLINE.split(text):
        if not part:
            continue
        if part.startswith("**") and part.endswith("**"):
            out.append(r"\textbf{" + soften(esc(part[2:-2])) + "}")
        elif part.startswith(BT) and part.endswith(BT) and len(part) > 2:
            out.append(r"\texttt{" + soften(esc(part[1:-1])) + "}")
        elif part.startswith("[") and "](" in part:
            m = re.match(r"\[([^\]]+)\]\(([^)]+)\)", part)
            url = m.group(2).replace("%", r"\%").replace("#", r"\#") if m else ""
            out.append(r"\href{" + url + "}{" + soften(esc(m.group(1))) + "}")
        else:
            out.append(soften(esc(part)))
    return "".join(out)


def colwidths(rows, ncol, wide=False):
    # rows 最后一行是表头。先按表头长度给每列保底宽度（避免“优先级/状态”竖排单字），
    # 剩余版心按各列平均内容长度分配；宽表（>=8 列）改用 footnotesize + 2pt 列距。
    header = rows[-1] if rows else [""] * ncol
    tabpt = 2.0 if wide else 3.0
    usable = max(4.0, TEXTWIDTH_CM - ncol * 2 * tabpt / 72.0 * 2.54)
    mins, weights = [], []
    for j in range(ncol):
        hlen = len(header[j]) if j < len(header) else 2
        if wide:
            m = max(0.75, min(2.4, hlen * 0.32 + 0.22))
        else:
            m = max(1.1, min(3.2, hlen * 0.42 + 0.35))
        lens = [len(r[j]) for r in rows[:-1] if j < len(r)]
        avg = (sum(lens) / len(lens)) if lens else 1.0
        mins.append(m)
        weights.append(max(0.6, min(14.0, avg)))
    total_min = sum(mins)
    if total_min >= usable:
        return [usable * m / total_min for m in mins]
    rem = usable - total_min
    tw = sum(weights)
    return [mins[j] + rem * weights[j] / tw for j in range(ncol)]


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
\usepackage{xcolor}
\usepackage{listings}
\usepackage[hidelinks]{hyperref}
\lstset{basicstyle=\ttfamily\small,breaklines=true,frame=single,columns=fullflexible,
        backgroundcolor=\color{gray!8},showstringspaces=false}
\setCJKmainfont{SimSun}[BoldFont=SimHei]
\setCJKfamilyfont{zhhei}{SimHei}
\setmainfont{Times New Roman}
\setcounter{secnumdepth}{0}
\setcounter{tocdepth}{2}
\titleformat{\section}{\heiti\zihao{3}}{\thesection}{0.4em}{}
\titlespacing{\section}{0pt}{14pt}{8pt}
\titleformat{\subsection}{\heiti\zihao{4}}{\thesubsection}{0.4em}{}
\titlespacing{\subsection}{0pt}{10pt}{6pt}
\titleformat{\subsubsection}{\heiti\zihao{-4}}{\thesubsubsection}{0.4em}{}
\titlespacing{\subsubsection}{0pt}{8pt}{4pt}
\linespread{1.4}
\pagestyle{fancy}
\fancyhf{}
\cfoot{\thepage}
\renewcommand{\headrulewidth}{0pt}
\setlength{\parindent}{2em}
\renewcommand{\arraystretch}{1.25}
\setlength{\tabcolsep}{3pt}
\sloppy
\setlength{\emergencystretch}{3em}
\begin{document}
"""


def cover(doc):
    return r"""\begin{titlepage}
\centering
\vspace*{1.0cm}
{\heiti\zihao{2} 国防科技大学}\\[0.35cm]
{\heiti\zihao{3} 智能科学学院}\\[0.15cm]
{\heiti\zihao{4} 《软件技术基础》课程实践项目}\\[0.8cm]
{\heiti\zihao{1} """ + esc(doc["title"]) + r"""}\\[0.5cm]
{\heiti\zihao{3} 可视化兵力部署与推演模拟系统}\\[0.9cm]
{\zihao{-4}
\begin{tabular}{r@{\quad}l}
文档编号 & """ + doc["no"] + r""" \\
版　　本 & """ + doc["ver"] + r""" \\
文档状态 & 定稿（开发完毕） \\
项目代号 & HD \\
课　　程 & 软件技术基础 \\
指导教员 & 庄东晔 \\
小　　组 & 第 1 组 \\
组　　长 & 邝代盛（202405734048） \\
组　　员 & 朱昊天（202405734052） \\
        & 刘泽霖（202405734021） \\
        & 胡日升（202405734033） \\
编写日期 & 2026 年 12 月 14 日 \\
\end{tabular}}
\vfill
{\zihao{4} 二〇二六年十二月}
\end{titlepage}
"""


def build(doc):
    src = os.path.join(DOCS, doc["src"])
    lines = open(src, encoding="utf-8").read().split("\n")
    body = []
    i = 0
    table_seq = {}
    cur_sec = ""
    skipped_meta = False
    while i < len(lines):
        s = lines[i].strip()

        if s.startswith("| 项 | 内容 |") and not skipped_meta:
            while i < len(lines) and lines[i].strip().startswith("|"):
                i += 1
            skipped_meta = True
            continue

        m = re.match(r"^!\[(.*?)\]\((.*?)\)$", s)
        if m:
            rel = m.group(2).replace("../", "")
            pdf = os.path.join(REPO, rel).replace(".png", ".pdf").replace("/images/", "/tikz/")
            img = pdf if os.path.exists(pdf) else os.path.join(REPO, rel)
            if not os.path.exists(img):
                print("!! 缺图:", img)
                i += 1
                continue
            if img.endswith(".pdf"):
                d = fitz.open(img)
                rect = d[0].rect
                d.close()
                wpt, hpt = rect.width, rect.height
            else:
                from PIL import Image
                im = Image.open(img)
                wpt, hpt = im.size
            scale = min(TEXTWIDTH_CM / (wpt / 72 * 2.54), 20.0 / (hpt / 72 * 2.54))
            body.append(r"\begin{center}")
            body.append(r"\includegraphics[width=%.2fcm]{%s}"
                        % ((wpt / 72 * 2.54) * scale, img.replace("\\", "/")))
            body.append(r"\end{center}")
            i += 1
            continue

        if re.match(r"^图\s*\d+-\d+", s):
            body.append(r"\begin{center}\small " + inline(s) + r"\end{center}")
            body.append(r"\vspace{6pt}")
            i += 1
            continue

        if s.startswith(BT * 3):
            i += 1
            code = []
            while i < len(lines) and not lines[i].strip().startswith(BT * 3):
                code.append(lines[i])
                i += 1
            i += 1
            body.append(r"\begin{lstlisting}")
            body.extend(code)
            body.append(r"\end{lstlisting}")
            continue

        m = re.match(r"^(#{1,4})\s+(.*)$", s)
        if m:
            level = len(m.group(1))
            text = m.group(2).strip()
            if level == 1:
                i += 1
                continue
            cur_sec = text
            if level == 2:
                body.append(r"\section{" + inline(text) + "}")
            elif level == 3:
                body.append(r"\subsection{" + inline(text) + "}")
            else:
                body.append(r"\subsubsection{" + inline(text) + "}")
            i += 1
            continue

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
            n = table_seq.get(cur_sec, 0) + 1
            table_seq[cur_sec] = n
            ch = re.match(r"^(\d+)", cur_sec)
            chap = ch.group(1) if ch else "0"
            wide = ncol >= 8
            widths = colwidths(rows + [header], ncol, wide=wide)
            body.append(r"\begin{center}\small 表 %s-%d　%s\end{center}"
                        % (chap, n, inline(cur_sec)))
            if wide:
                body.append(r"\begingroup\footnotesize\setlength{\tabcolsep}{2pt}")
            else:
                body.append(r"\begingroup\small")
            body.append(r"\begin{longtable}{" + "".join(r">{\raggedright\arraybackslash}p{%.2fcm}" % w for w in widths) + "}")
            body.append(r"\hline")
            body.append(" & ".join(r"\textbf{" + inline(h) + "}" for h in header) + r" \\ \hline")
            body.append(r"\endfirsthead")
            body.append(r"\hline")
            body.append(" & ".join(r"\textbf{" + inline(h) + "}" for h in header) + r" \\ \hline")
            body.append(r"\endhead")
            for row in rows:
                cells = [inline(c) for c in (row + [""] * ncol)[:ncol]]
                body.append(" & ".join(cells) + r" \\ \hline")
            body.append(r"\end{longtable}")
            body.append(r"\endgroup")
            body.append(r"\vspace{4pt}")
            continue

        if s.startswith("- "):
            items = []
            while i < len(lines) and lines[i].strip().startswith("- "):
                items.append(lines[i].strip()[2:])
                i += 1
            body.append(r"\begin{itemize}[leftmargin=2em,itemsep=1pt,topsep=2pt]")
            for item in items:
                body.append(r"\item " + inline(item))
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
            for item in items:
                body.append(r"\item " + inline(item))
            body.append(r"\end{enumerate}")
            continue

        if s.startswith(">"):
            body.append(r"\begin{quote}\small " + inline(s.lstrip("> ").strip()) + r"\end{quote}")
            i += 1
            continue

        if s in ("", "---"):
            i += 1
            continue

        body.append(inline(s))
        body.append("")
        i += 1

    tex = (PRE + cover(doc) + "\\setcounter{page}{2}\n\\tableofcontents\n\\newpage\n"
           "\\setcounter{page}{3}\n" + "\n".join(body) + "\n\\end{document}\n")
    os.makedirs(BUILD, exist_ok=True)
    name = os.path.splitext(doc["src"])[0]
    tex_path = os.path.join(BUILD, name + ".tex")
    open(tex_path, "w", encoding="utf-8", newline="\n").write(tex)

    for _ in range(2):
        proc = subprocess.run(["xelatex", "-interaction=nonstopmode", "-halt-on-error",
                               name + ".tex"], cwd=BUILD, capture_output=True,
                              text=True, encoding="utf-8", errors="replace")
        if proc.returncode != 0:
            errors = [l for l in (proc.stdout or "").split("\n") if l.startswith("!")]
            print("编译失败:", doc["src"], errors[:6])
            return False

    out_pdf = os.path.join(DOCS, doc["out"])
    shutil.copy(os.path.join(BUILD, name + ".pdf"), out_pdf)
    pdf = fitz.open(out_pdf)
    print("OK", doc["out"], pdf.page_count, "页", os.path.getsize(out_pdf) // 1024, "KB")
    pdf.close()
    return True


if __name__ == "__main__":
    ok = True
    for document in DOCUMENTS:
        ok = build(document) and ok
    sys.exit(0 if ok else 1)
