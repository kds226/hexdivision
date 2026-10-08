# -*- coding: utf-8 -*-
"""把 docs/requirements.md 构建为正式格式的 Word 文档。

格式规范：
  页面 A4，页边距 上下 2.54cm、左右 3.17cm
  正文 宋体 小四(12pt)，1.5 倍行距，首行缩进 2 字符
  标题 黑体，一级 16pt / 二级 14pt / 三级 12pt
  表格 宋体 五号(10.5pt)，表头加粗 + 浅灰底纹，细边框
  图 居中，图注在图下；表题在表上
  封面单独一节不编页码；目录与正文一节，页码从 1 起
  全部字体颜色为黑色
"""
import os
import re
import sys

from docx import Document
from docx.enum.section import WD_SECTION
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH, WD_LINE_SPACING
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Cm, Pt, RGBColor
from PIL import Image

sys.stdout.reconfigure(encoding="utf-8")

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(REPO, "docs", "requirements.md")
OUT = os.path.join(REPO, "docs", "HD-SRS-001-requirements-v0.1.docx")
IMG_DIR = os.path.join(REPO, "assets", "images")
CONTENT_WIDTH_CM = 21.0 - 3.17 * 2

FIG_TITLES = {
    "dataflow": "数据流图",
    "usecase": "用例模型",
    "er-model": "数据模型（ER 图）",
    "uml-class": "数据模型（UML 类图）",
    "unit-state": "单元状态图",
    "combat-sequence": "一次交战的顺序图",
    "turn-activity": "一回合的活动图",
}

BLACK = RGBColor(0, 0, 0)


# ---------- 底层工具 ----------
def set_run_font(run, ea="宋体", ascii_f="Times New Roman", size=12, bold=False):
    run.font.name = ascii_f
    run.font.size = Pt(size)
    run.font.bold = bold
    run.font.color.rgb = BLACK
    rpr = run._element.get_or_add_rPr()
    rfonts = rpr.get_or_add_rFonts()
    rfonts.set(qn("w:ascii"), ascii_f)
    rfonts.set(qn("w:hAnsi"), ascii_f)
    rfonts.set(qn("w:eastAsia"), ea)


def style_font(style, ea, ascii_f, size, bold):
    style.font.name = ascii_f
    style.font.size = Pt(size)
    style.font.bold = bold
    style.font.color.rgb = BLACK
    rpr = style.element.get_or_add_rPr()
    rfonts = rpr.get_or_add_rFonts()
    rfonts.set(qn("w:ascii"), ascii_f)
    rfonts.set(qn("w:hAnsi"), ascii_f)
    rfonts.set(qn("w:eastAsia"), ea)


def add_field(paragraph, instr):
    r = paragraph.add_run()
    b = OxmlElement("w:fldChar"); b.set(qn("w:fldCharType"), "begin")
    i = OxmlElement("w:instrText"); i.set(qn("xml:space"), "preserve"); i.text = instr
    s = OxmlElement("w:fldChar"); s.set(qn("w:fldCharType"), "separate")
    t = OxmlElement("w:t"); t.text = "1"
    e = OxmlElement("w:fldChar"); e.set(qn("w:fldCharType"), "end")
    for x in (b, i, s, t, e):
        r._element.append(x)
    return r


def shade(cell, fill="D9D9D9"):
    tcpr = cell._tc.get_or_add_tcPr()
    sh = OxmlElement("w:shd")
    sh.set(qn("w:val"), "clear"); sh.set(qn("w:color"), "auto"); sh.set(qn("w:fill"), fill)
    tcpr.append(sh)


def set_cell_margins(table, top=40, bottom=40, left=80, right=80):
    tblpr = table._tbl.tblPr
    mar = OxmlElement("w:tblCellMar")
    for tag, val in (("top", top), ("left", left), ("bottom", bottom), ("right", right)):
        el = OxmlElement(f"w:{tag}"); el.set(qn("w:w"), str(val)); el.set(qn("w:type"), "dxa"); mar.append(el)
    tblpr.append(mar)


def add_borders(table):
    tblpr = table._tbl.tblPr
    borders = OxmlElement("w:tblBorders")
    for edge in ("top", "left", "bottom", "right", "insideH", "insideV"):
        el = OxmlElement(f"w:{edge}")
        el.set(qn("w:val"), "single"); el.set(qn("w:sz"), "4")
        el.set(qn("w:space"), "0"); el.set(qn("w:color"), "000000")
        borders.append(el)
    tblpr.append(borders)


# ---------- 内联解析 ----------
INLINE = re.compile(r"(\*\*.+?\*\*|`[^`]+`)")


def add_inline(p, text, ea="宋体", size=12, base_bold=False):
    for part in INLINE.split(text):
        if not part:
            continue
        if part.startswith("**") and part.endswith("**"):
            set_run_font(p.add_run(part[2:-2]), ea=ea, size=size, bold=True)
        elif part.startswith("`") and part.endswith("`"):
            r = p.add_run(part[1:-1])
            set_run_font(r, ea="Consolas", ascii_f="Consolas", size=size - 1, bold=base_bold)
        else:
            set_run_font(p.add_run(part), ea=ea, size=size, bold=base_bold)


# ---------- 文档骨架 ----------
doc = Document()
st = doc.styles["Normal"]
style_font(st, "宋体", "Times New Roman", 12, False)
st.paragraph_format.line_spacing_rule = WD_LINE_SPACING.ONE_POINT_FIVE

for name, size in (("Heading 1", 16), ("Heading 2", 14), ("Heading 3", 12)):
    s = doc.styles[name]
    style_font(s, "黑体", "Times New Roman", size, True)
    s.paragraph_format.space_before = Pt(12)
    s.paragraph_format.space_after = Pt(6)
    s.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE

sec = doc.sections[0]
sec.page_width, sec.page_height = Cm(21.0), Cm(29.7)
for s_ in (sec,):
    s_.top_margin = s_.bottom_margin = Cm(2.54)
    s_.left_margin = s_.right_margin = Cm(3.17)


def para_rule():
    """整幅横线（段落下边框）。"""
    p = doc.add_paragraph()
    p.paragraph_format.space_before = Pt(0)
    p.paragraph_format.space_after = Pt(0)
    ppr = p._p.get_or_add_pPr()
    pbdr = OxmlElement("w:pBdr")
    bottom = OxmlElement("w:bottom")
    bottom.set(qn("w:val"), "single")
    bottom.set(qn("w:sz"), "12")
    bottom.set(qn("w:space"), "1")
    bottom.set(qn("w:color"), "000000")
    pbdr.append(bottom)
    ppr.append(pbdr)
    return p


def para(text="", ea="宋体", size=12, align=None, indent=True, space_after=6, bold=False):
    p = doc.add_paragraph()
    if align is not None:
        p.alignment = align
    p.paragraph_format.space_after = Pt(space_after)
    if indent:
        p.paragraph_format.first_line_indent = Pt(size * 2)
    if text:
        add_inline(p, text, ea=ea, size=size, base_bold=bold)
    return p


# ---------- 封面 ----------
for _ in range(1):
    para("", indent=False, space_after=0)
para("国防科技大学", ea="黑体", size=22, align=WD_ALIGN_PARAGRAPH.CENTER, indent=False, space_after=6, bold=True)
para("智能科学学院", ea="黑体", size=15, align=WD_ALIGN_PARAGRAPH.CENTER, indent=False, space_after=4)
para("《软件技术基础》课程实践项目", ea="宋体", size=13, align=WD_ALIGN_PARAGRAPH.CENTER, indent=False, space_after=8)
para_rule()
para("", indent=False, space_after=0)
para("软件需求规格说明书", ea="黑体", size=26, align=WD_ALIGN_PARAGRAPH.CENTER, indent=False, space_after=14, bold=True)
para("可视化兵力部署与推演模拟系统", ea="黑体", size=17, align=WD_ALIGN_PARAGRAPH.CENTER, indent=False, space_after=0)
para("", indent=False, space_after=0)
para_rule()
for _ in range(3):
    para("", indent=False, space_after=0)

cover = [
    ("文档编号", "HD-SRS-001"),
    ("文档版本", "v0.1"),
    ("文档状态", "草稿"),
    ("项目代号", "HD"),
    ("课程名称", "软件技术基础"),
    ("指导教员", "庄东晔"),
    ("小组名称", "第 __ 组"),
    ("组长姓名", "邝代盛（20240573408）"),
    ("组员名单", "朱昊天　刘泽霖　胡日升"),
    ("编写日期", "2026 年 10 月 8 日"),
]
tb = doc.add_table(rows=len(cover), cols=2)
tb.alignment = WD_TABLE_ALIGNMENT.CENTER
set_cell_margins(tb)
for i, (k, v) in enumerate(cover):
    for j, txt in enumerate((k, v)):
        cell = tb.cell(i, j)
        cell.width = Cm(4.0 if j == 0 else 8.4)
        p = cell.paragraphs[0]
        p.alignment = WD_ALIGN_PARAGRAPH.RIGHT if j == 0 else WD_ALIGN_PARAGRAPH.LEFT
        p.paragraph_format.space_after = Pt(1)
        p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE
        set_run_font(p.add_run(txt), ea="宋体", size=12)
for row in tb.rows:
    for cell in row.cells:
        tcpr = cell._tc.get_or_add_tcPr()
        bd = OxmlElement("w:tcBorders")
        for edge in ("top", "left", "bottom", "right"):
            el = OxmlElement(f"w:{edge}")
            el.set(qn("w:val"), "nil")
            bd.append(el)
        tcpr.append(bd)

for _ in range(2):
    para("", indent=False, space_after=0)
para("二〇二六年十月", ea="宋体", size=14, align=WD_ALIGN_PARAGRAPH.CENTER, indent=False, space_after=0)

# ---------- 分节：目录与正文 ----------
doc.add_section(WD_SECTION.NEW_PAGE)
sec2 = doc.sections[-1]
sec2.page_width, sec2.page_height = Cm(21.0), Cm(29.7)
sec2.top_margin = sec2.bottom_margin = Cm(2.54)
sec2.left_margin = sec2.right_margin = Cm(3.17)
sec2.footer.is_linked_to_previous = False
fp = sec2.footer.paragraphs[0]
fp.alignment = WD_ALIGN_PARAGRAPH.CENTER
add_field(fp, "PAGE")
for r in fp.runs:
    set_run_font(r, size=10.5)

# 目录
para("目　　录", ea="黑体", size=16, align=WD_ALIGN_PARAGRAPH.CENTER, indent=False, space_after=12, bold=True)
toc_p = doc.add_paragraph()
tr = toc_p.add_run()
f1 = OxmlElement("w:fldChar"); f1.set(qn("w:fldCharType"), "begin")
it = OxmlElement("w:instrText"); it.set(qn("xml:space"), "preserve"); it.text = 'TOC \\o "1-3" \\h \\z \\u'
f2 = OxmlElement("w:fldChar"); f2.set(qn("w:fldCharType"), "separate")
tt = OxmlElement("w:t"); tt.text = "（在 Word 中按 F9 或右键“更新域”生成目录）"
f3 = OxmlElement("w:fldChar"); f3.set(qn("w:fldCharType"), "end")
for x in (f1, it, f2, tt, f3):
    tr._element.append(x)
doc.add_paragraph()

# ---------- 正文 ----------
lines = open(SRC, encoding="utf-8-sig").read().split("\n")
i = 0
chapter = "0"
current_section = ""
tab_seq = 0
fig_seq = 0
skipped_first_table = False
in_meta = False

while i < len(lines):
    ln = lines[i]
    s = ln.strip()

    # 元信息表（文档开头那张）跳过，封面已含
    if s.startswith("| 项 | 内容 |") and not skipped_first_table:
        while i < len(lines) and lines[i].strip().startswith("|"):
            i += 1
        skipped_first_table = True
        continue

    # 图片：![图注](相对路径)
    mimg = re.match(r"^!\[(.*?)\]\((.*?)\)$", s)
    if mimg:
        rel = mimg.group(2).replace("../", "")
        path = os.path.join(REPO, rel.replace("/", os.sep))
        if os.path.exists(path):
            with Image.open(path) as im:
                w, h = im.size
            disp_w = CONTENT_WIDTH_CM
            disp_h = disp_w * h / w
            if disp_h > 20.5:
                disp_h = 20.5
                disp_w = disp_h * w / h
            p = doc.add_paragraph()
            p.alignment = WD_ALIGN_PARAGRAPH.CENTER
            p.paragraph_format.space_before = Pt(8)
            p.paragraph_format.space_after = Pt(3)
            p.paragraph_format.keep_with_next = True
            p.add_run().add_picture(path, width=Cm(disp_w), height=Cm(disp_h))
        else:
            print("!! 缺图:", path)
        i += 1
        continue

    # 图注：图 N-M　标题
    if re.match(r"^图\s*\d+-\d+", s):
        cp = doc.add_paragraph()
        cp.alignment = WD_ALIGN_PARAGRAPH.CENTER
        cp.paragraph_format.space_after = Pt(12)
        set_run_font(cp.add_run(s.replace("　", "　")), ea="宋体", size=10.5)
        i += 1
        continue

    # 标题
    m = re.match(r"^(#{1,4})\s+(.*)$", s)
    if m:
        lvl, txt = len(m.group(1)), m.group(2).strip()
        if lvl == 1:
            doc.add_page_break()
            h = doc.add_heading(level=1); h.alignment = WD_ALIGN_PARAGRAPH.CENTER
            set_run_font(h.add_run(txt), ea="黑体", size=16, bold=True)
        else:
            if lvl == 2:
                mc = re.match(r"^(\d+)", txt)
                if mc:
                    chapter = mc.group(1)
                    tab_seq = 0
            h = doc.add_heading(level=lvl)
            size4 = {2: 14, 3: 12, 4: 12}.get(lvl, 12)
            set_run_font(h.add_run(txt), ea="黑体", size=size4, bold=True)
            if lvl >= 2:
                current_section = re.sub(r'^\d+(\.\d+)*\s*', '', txt)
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
        tab_seq += 1
        cap = doc.add_paragraph(); cap.alignment = WD_ALIGN_PARAGRAPH.CENTER
        cap.paragraph_format.space_before = Pt(6); cap.paragraph_format.space_after = Pt(2)
        cap.paragraph_format.keep_with_next = True
        set_run_font(cap.add_run(f"表 {chapter}-{tab_seq}　{current_section}"), ea="宋体", size=10.5)
        t = doc.add_table(rows=1 + len(rows), cols=len(header))
        t.alignment = WD_TABLE_ALIGNMENT.CENTER
        t.style = "Table Grid"
        add_borders(t); set_cell_margins(t)
        for j, txt in enumerate(header):
            c = t.cell(0, j); p = c.paragraphs[0]
            p.alignment = WD_ALIGN_PARAGRAPH.CENTER
            p.paragraph_format.space_after = Pt(0)
            add_inline(p, txt, size=10.5, base_bold=True)
            shade(c)
        for ri, row in enumerate(rows, start=1):
            for j in range(len(header)):
                txt = row[j] if j < len(row) else ""
                c = t.cell(ri, j); p = c.paragraphs[0]
                p.paragraph_format.space_after = Pt(0)
                p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.SINGLE
                add_inline(p, txt, size=10.5)
        doc.add_paragraph().paragraph_format.space_after = Pt(4)
        continue

    # 列表
    if s.startswith("- "):
        p = doc.add_paragraph(style="List Bullet")
        p.paragraph_format.space_after = Pt(2)
        p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.ONE_POINT_FIVE
        add_inline(p, s[2:])
        i += 1
        continue
    m = re.match(r"^(\d+)\.\s+(.*)$", s)
    if m:
        p = doc.add_paragraph(style="List Number")
        p.paragraph_format.space_after = Pt(2)
        add_inline(p, m.group(2))
        i += 1
        continue

    if s == "---" or s == "":
        i += 1
        continue

    para(s)
    i += 1

doc.save(OUT)
print("saved:", OUT, os.path.getsize(OUT) // 1024, "KB")
