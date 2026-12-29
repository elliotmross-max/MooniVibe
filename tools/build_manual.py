#!/usr/bin/env python3
"""build_manual.py -- rebuild docs/MooniVibe-manual.pdf.

Needs python-docx and LibreOffice (soffice) with the Liberation fonts.
"""
import subprocess
import tempfile
from pathlib import Path

from docx import Document
from docx.shared import Inches, Pt, RGBColor

ACCENT = RGBColor(0xC7, 0x56, 0x3A)
INK = RGBColor(0x1A, 0x1A, 0x1A)
ROOT = Path(__file__).resolve().parent.parent

CONTROLS = [
    ("Speed", "lamp sweep rate, 0.02 to 12 Hz"),
    ("Intensity", "sweep depth"),
    ("Mode", "Vibrato or Chorus"),
    ("Mix", "dry against wet, in Chorus (Vibrato is all wet)"),
    ("Output", "level"),
    ("Lamp LFO", "the second LFO's rate"),
    ("Lamp Bias", "where the sweep sits at rest"),
    ("Capacitor", "all-pass corner frequency: Stock 220n, Dark 100n, Mid 47n, Bright 22n"),
    ("Lamp", "how evenly the photocells match: Matched, Stock, Wide, Drift"),
    ("Drive Res", "how hard the signal hits the circuit: Clean 100k, Stock 47k, Hot 22k, Slam 10k"),
    ("Diodes", "clipping: None, Silicon, Germanium, LED"),
    ("Stages", "4 stages or 6 stages"),
    ("LFO Shape", "Sine, Triangle, Soft Square"),
    ("Stereo Spread", "offsets the two channels"),
    ("Cell Mismatch", "how much of the Lamp setting's mismatch is applied"),
]


def main():
    doc = Document()
    section = doc.sections[0]
    section.page_width, section.page_height = Inches(8.5), Inches(11)
    for side in ("left_margin", "right_margin", "top_margin", "bottom_margin"):
        setattr(section, side, Inches(1))

    normal = doc.styles["Normal"]
    normal.font.name = "Liberation Sans"
    normal.font.size = Pt(10.5)
    normal.font.color.rgb = INK
    normal.paragraph_format.space_before = Pt(0)
    normal.paragraph_format.space_after = Pt(6)
    normal.paragraph_format.line_spacing = 1.15

    for name, size, color, before, after in (("Title", 20, ACCENT, 17, 0),
                                             ("Heading 1", 12, INK, 10, 0)):
        style = doc.styles[name]
        style.font.name = "Liberation Sans"
        style.font.size = Pt(size)
        style.font.bold = True
        style.font.color.rgb = color
        fmt = style.paragraph_format
        fmt.space_before, fmt.space_after = Pt(before), Pt(after)
        fmt.line_spacing = 1.15
        # python-docx's built-in styles carry a theme font and a rule; drop both
        rpr = style.element.get_or_add_rPr()
        fonts = rpr.rFonts
        for attr in list(fonts.attrib):
            if attr.endswith("Theme"):
                del fonts.attrib[attr]
        ppr = style.element.get_or_add_pPr()
        for border in ppr.findall("{http://schemas.openxmlformats.org/wordprocessingml/2006/main}pBdr"):
            ppr.remove(border)

    def para(text="", style=None):
        return doc.add_paragraph(text, style=style)

    def aside(text):
        run = para().add_run(text)
        run.italic = True
        run.font.color.rgb = ACCENT

    doc.core_properties.title = "MooniVibe"
    para("MooniVibe", "Title")
    para("A stereo phase shifter for Ableton Move. A Schwung audio FX.")

    para("What it is", "Heading 1")
    para("Four all-pass stages whose corner frequencies are swept by a lamp-driven LFO. "
         "The sweep moves a comb of notches through the signal. The photocells are "
         "deliberately mismatched, so the stages never move quite together, and Stereo "
         "Spread offsets the two channels. Six stages are available for a deeper, more "
         "vocal sweep.")
    aside("Every part is swappable, which is the point of the instrument. The combinations "
          "are where the character comes from: a slow, matched, clean sweep is a gentle "
          "chorus, and a fast drifting one with germanium clipping is something else "
          "entirely.")

    para("The controls", "Heading 1")
    for name, what in CONTROLS:
        p = para()
        p.add_run(name + ". ").bold = True
        p.add_run(what)
    aside("The effect can be subtle at low Intensity and Mix. That is the circuit, not a "
          "fault: a phase shifter sums the swept signal back against the dry one, and the "
          "notches only deepen as the two combine. Raise Intensity for a wider sweep and "
          "Mix for more of the wet signal.")

    para("Installing on Move", "Heading 1")
    para("Install from Schwung Manager, or from the release tarball: it holds one "
         "moonivibe folder, which goes in modules/audio_fx/. Reboot, then add MooniVibe "
         "to a Signal Chain slot. Schwung Manager's Remote UI page has a web panel for it.")

    with tempfile.TemporaryDirectory() as tmp:
        docx = Path(tmp) / "MooniVibe-manual.docx"
        doc.save(docx)
        subprocess.run(["soffice", "--headless", "--convert-to", "pdf",
                        "--outdir", str(ROOT / "docs"), str(docx)], check=True)


if __name__ == "__main__":
    main()
