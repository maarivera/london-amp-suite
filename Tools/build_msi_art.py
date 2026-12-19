#!/usr/bin/env python3
"""Builds the MSI installer bitmaps from the Inno Setup art in installer/.

usage: build_msi_art.py [installer dir]

Writes (24-bit BMP, the sizes WiX's standard dialogs expect):
  msi_dialog.bmp  493 x 312  welcome/finish pages: the dark art panel on the left, cream where the text goes
  msi_banner.bmp  493 x 58   top strip of the inner pages: cream, app icon on the right
"""
import sys, os
from PIL import Image, ImageDraw

DIR = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '..', 'installer')
CREAM, LINE = (246, 241, 232), (222, 214, 200)

side = Image.open(os.path.join(DIR, 'wizard_side.png')).convert('RGB')
card = Image.open(os.path.join(DIR, 'wizard_card.png')).convert('RGBA')

# dialog: WiX puts the welcome text at x=135 of 370 dialog units, so the art may use the left ~175 px
dlg = Image.new('RGB', (493, 312), CREAM)
panel_w = 170
scale = 312 / side.height
art = side.resize((max(panel_w, round(side.width * scale)), 312), Image.LANCZOS)
x0 = (art.width - panel_w) // 2
dlg.paste(art.crop((x0, 0, x0 + panel_w, 312)), (0, 0))
dlg.save(os.path.join(DIR, 'msi_dialog.bmp'))

# banner: title text sits on the left, so the icon goes on the right; thin rule along the bottom
ban = Image.new('RGB', (493, 58), CREAM)
icon = card.crop((70, 44, 390, 364)).resize((46, 46), Image.LANCZOS)   # the icon square inside the card
ban.paste(icon, (493 - 46 - 8, 6), icon)
ImageDraw.Draw(ban).line([(0, 57), (492, 57)], fill=LINE)
ban.save(os.path.join(DIR, 'msi_banner.bmp'))
print('wrote msi_dialog.bmp and msi_banner.bmp in', DIR)
