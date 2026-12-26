#!/usr/bin/env python3
"""Build the MOD pedal face (modgui) from the original plugin's UI art in ../ui.

Positions and sizes come from ui/positions.csv and the desktop editor's layout (1900x1450 texture
pixels), scaled by S. Writes modgui.ttl and modgui/ into the bundle. Run from mod/:
    python3 tools/build_face.py bundle/noamp-lrdi.lv2
then tools/render_face.py for the screenshot and thumbnail.
"""
import os, sys
from PIL import Image, ImageDraw, ImageFont

S = 0.3                       # texture px -> face px
W, H = round(1900 * S), round(1450 * S)   # 570 x 435
HERE = os.path.dirname(os.path.abspath(__file__))
UI = os.path.join(HERE, '..', '..', 'ui')
ANTON = os.path.join(HERE, '..', '..', 'src', 'ui', 'fonts', 'Anton-Regular.ttf')
BOLD = '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'
YELLOW, DIM = (0xFF, 0xE0, 0x4C), (0x73, 0x65, 0x22)
KNOB, BTN, FOOT, LED = 75, 36, 78, 35
FRAMES = 65                   # knob strip, -135..+135 degrees like the desktop knobs

# centres in texture pixels: (V1 Early/Late, V2); None = not on that layout
POS = {
    'level': ((253, 287), (253, 287)), 'blend': ((599, 287), (599, 287)),
    'treble': ((946, 287), (946, 287)), 'drive': ((1639, 287), (1639, 287)),
    'bass': ((1292, 287), (1136, 596)), 'presence': ((1116, 587), (1292, 287)),
    'mid': (None, (786, 596)),
    'led': ((1397, 782), (1408, 790)),
    'foot': ((1680, 1255), (1680, 1255)),
    'mid_shift': (None, (622, 863)), 'bass_shift': (None, (787, 863)),
}


def q(im):
    """256-colour PNG (keeps the bundle small, docs/modgui.md)."""
    return im.quantize(256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)


def box(c, w, h):
    return round(c[0] * S - w / 2), round(c[1] * S - h / 2)


def text_img(text, font, colour, stretch=1.0):
    l, t, r, b = font.getbbox(text)
    im = Image.new('RGBA', (r - l + 4, b - t + 4), (0, 0, 0, 0))
    ImageDraw.Draw(im).text((2 - l, 2 - t), text, font=font, fill=colour)
    if stretch != 1.0:
        im = im.resize((round(im.width * stretch), im.height), Image.LANCZOS)
    return im


def main(bundle):
    out = os.path.join(bundle, 'modgui')
    os.makedirs(out, exist_ok=True)
    tex = lambda n: Image.open(os.path.join(UI, n)).convert('RGBA')

    for rev in ('v1e', 'v1l', 'v2'):
        q(tex('lrdi_%s_texture.png' % rev).resize((W, H), Image.LANCZOS)).save(os.path.join(out, 'face-%s.png' % rev))

    # knob strip: the desktop rotates the same sprite; frame 0 = minimum = -135 degrees
    knob = tex('plastic_knob.png')
    strip = Image.new('RGBA', (KNOB * FRAMES, KNOB), (0, 0, 0, 0))
    for i in range(FRAMES):
        ang = -135 + 270 * i / (FRAMES - 1)
        strip.paste(knob.rotate(-ang, resample=Image.BICUBIC).resize((KNOB, KNOB), Image.LANCZOS), (i * KNOB, 0))
    q(strip).save(os.path.join(out, 'knob.png'))

    def pair(a, b, size, name):
        st = Image.new('RGBA', (size * 2, size), (0, 0, 0, 0))
        st.paste(tex(a).resize((size, size), Image.LANCZOS), (0, 0))
        st.paste(tex(b).resize((size, size), Image.LANCZOS), (size, 0))
        q(st).save(os.path.join(out, name))
    pair('footswitch_up.png', 'footswitch_down.png', FOOT, 'foot.png')   # [up | pressed]
    pair('button_up.png', 'button_down.png', BTN, 'button.png')
    pair('red_led_off.png', 'red_led_on.png', LED, 'led.png')            # [off | on]

    # revision selector, as ThreePositionSwitch draws it: body + three Anton labels, the active
    # one bright. One frame per position.
    h = 210 * S; sc = h / 65
    bodyW, bodyH, gap = 20 * sc, 60 * sc, 4 * sc
    selW = round(bodyW + gap + 145 * sc * 1.3) + 2
    selH = round(h)
    font = ImageFont.truetype(ANTON, round(17.5 * sc))
    labels = ('V1 EARLY', 'V1 LATE', 'V2')
    sel = Image.new('RGBA', (selW * 3, selH), (0, 0, 0, 0))
    bodyY = (selH - bodyH) / 2
    for pos, img in enumerate(('selector_up.png', 'selector_mid.png', 'selector_down.png')):
        fr = Image.new('RGBA', (selW, selH), (0, 0, 0, 0))
        fr.paste(tex(img).resize((round(bodyW), round(bodyH)), Image.LANCZOS), (0, round(bodyY)))
        for n, lab in enumerate(labels):
            t = text_img(lab, font, YELLOW if n == pos else DIM, 1.3)
            cy = bodyY + bodyH / 3 * (n + 0.5)
            fr.alpha_composite(t, (round(bodyW + gap), round(cy - t.height / 2)))
        sel.paste(fr, (pos * selW, 0))
    q(sel).save(os.path.join(out, 'selector.png'))
    selLeft = round(175 * S - bodyW / 2)
    selTop = round(725 * S - selH / 2)

    # V2 shift readouts ("500/1000", "40/80"), the selected value bright: 2 frames each
    vals = {'mid_shift': (('500', '1000'), (633.5, 989), 196), 'bass_shift': (('40', '80'), (801, 989), 117)}
    vh = round(38 * 1.5 * S)
    vfont = ImageFont.truetype(BOLD, round(vh * 0.72))
    vcss = []
    for sym, ((a, b), c, w0) in vals.items():
        vw = round(w0 * 1.5 * S)
        st = Image.new('RGBA', (vw * 2, vh), (0, 0, 0, 0))
        for f in range(2):
            parts = [(a, f == 0), ('/', True), (b, f == 1)]
            ims = [text_img(t, vfont, YELLOW + ((255,) if on else (115,))) for t, on in parts]
            tw = sum(i.width - 4 for i in ims)
            x = f * vw + (vw - tw) // 2 - 2
            for i in ims:
                st.alpha_composite(i, (x, (vh - i.height) // 2))
                x += i.width - 4
        q(st).save(os.path.join(out, 'val-%s.png' % sym))
        l, t = box(c, vw, vh)
        vcss.append((sym, l, t, vw))

    # "Ported by HLG Audio Labs" credit with the HLG logo, small, just above "AMP" in the
    # wordmark, between the big A and the end of the P (V2's wordmark sits lower, under its yellow line). Drawn at 2x and shown
    # at half size so the tiny text stays sharp on high-density screens.
    logo = Image.open(os.path.join(HERE, '..', 'art', 'hlg-logo.png')).convert('RGBA')
    lh, cw = 2 * 12, 2 * 120          # fills the gap over "MP": 120 x 12 px on the face
    logo = logo.resize((round(logo.width * lh / logo.height), lh), Image.LANCZOS)
    tint = Image.new('RGBA', logo.size, YELLOW + (255,)); tint.putalpha(logo.getchannel('A'))
    size = 30
    while True:                        # largest text that fits beside the logo
        ctext = text_img('Ported by HLG Audio Labs', ImageFont.truetype(BOLD, size), YELLOW + (255,))
        if logo.width + 6 + ctext.width - 4 <= cw and ctext.height - 4 <= lh:
            break
        size -= 1
    credit = Image.new('RGBA', (cw, lh), (0, 0, 0, 0))
    credit.alpha_composite(tint, (0, 0))
    tx = cw - (ctext.width - 2)        # text right-aligned so the block spans the full width
    credit.alpha_composite(ctext, (tx, (lh - ctext.height) // 2 + 1))
    q(credit).save(os.path.join(out, 'credit.png'))
    creditW, creditH = cw // 2, lh // 2

    # ---- stylesheet ----
    P = '.nalr{{{cns}}}'
    css = ['/* NoAmp Low Rider DI face, built by mod/tools/build_face.py from the original UI art */',
           '%s { position: absolute; width: %dpx; height: %dpx; background-image: url(/resources/face-v1e.png{{{ns}}}); '
           'background-size: %dpx %dpx; }' % (P, W, H, W, H),
           '%s.rev1 { background-image: url(/resources/face-v1l.png{{{ns}}}); }' % P,
           '%s.rev2 { background-image: url(/resources/face-v2.png{{{ns}}}); }' % P,
           '%s .nalr-knob { position: absolute; width: %dpx; height: %dpx; z-index: 21; cursor: pointer; '
           'background-image: url(/resources/knob.png{{{ns}}}); background-repeat: no-repeat; }' % (P, KNOB, KNOB),
           '%s .nalr-foot { position: absolute; width: %dpx; height: %dpx; z-index: 21; cursor: pointer; '
           'background-image: url(/resources/foot.png{{{ns}}}); background-position: 0 0; }' % (P, FOOT, FOOT),
           '%s .nalr-foot:active { background-position: -%dpx 0; }' % (P, FOOT),
           '%s .nalr-btn { position: absolute; width: %dpx; height: %dpx; z-index: 21; cursor: pointer; '
           'background-image: url(/resources/button.png{{{ns}}}); background-position: 0 0; }' % (P, BTN, BTN),
           '%s .nalr-btn:active { background-position: -%dpx 0; }' % (P, BTN),
           '%s .nalr-led { position: absolute; width: %dpx; height: %dpx; z-index: 20; '
           'background-image: url(/resources/led.png{{{ns}}}); background-position: 0 0; }' % (P, LED, LED),
           '%s .nalr-led.on { background-position: -%dpx 0; }' % (P, LED),
           '%s .nalr-sel { position: absolute; left: %dpx; top: %dpx; width: %dpx; height: %dpx; z-index: 20; '
           'background-image: url(/resources/selector.png{{{ns}}}); background-position: 0 0; }' % (P, selLeft, selTop, selW, selH),
           '%s .nalr-zone { position: absolute; left: %dpx; width: %dpx; height: %dpx; z-index: 22; cursor: pointer; }'
           % (P, selLeft, selW, round(bodyH / 3))]
    for n in range(3):
        css.append('%s .nalr-zone.z%d { top: %dpx; }' % (P, n, round(selTop + bodyY + bodyH / 3 * n)))
    for n in range(3):
        css.append('%s .nalr-sel.p%d { background-position: -%dpx 0; }' % (P, n, n * selW))
    for sym, l, t, vw in vcss:
        css.append('%s .nalr-val-%s { position: absolute; left: %dpx; top: %dpx; width: %dpx; height: %dpx; z-index: 20; '
                   'transform: rotate(-14.5deg); background-image: url(/resources/val-%s.png{{{ns}}}); '
                   'background-position: 0 0; }' % (P, sym, l, t, vw, vh, sym))
        css.append('%s .nalr-val-%s.p1 { background-position: -%dpx 0; }' % (P, sym, vw))
    size = {'led': LED, 'foot': FOOT, 'mid_shift': BTN, 'bass_shift': BTN}
    for name, (v1, v2) in POS.items():
        sz = size.get(name, KNOB)
        if v1:
            css.append('%s .nalr-%s { left: %dpx; top: %dpx; }' % ((P, name) + box(v1, sz, sz)))
        if v2 and v2 != v1:
            css.append('%s.rev2 .nalr-%s { left: %dpx; top: %dpx; }' % ((P, name) + box(v2, sz, sz)))
    css.append('%s .nalr-credit { position: absolute; left: %dpx; top: %dpx; width: %dpx; height: %dpx; z-index: 20; '
               'opacity: 0.8; background-image: url(/resources/credit.png{{{ns}}}); background-size: %dpx %dpx; }'
               % (P, 281, 307, creditW, creditH, creditW, creditH))
    css.append('%s.rev2 .nalr-credit { left: 276px; top: 332px; }' % P)
    css.append('%s .nalr-v2only { display: none; }' % P)
    css.append('%s.rev2 .nalr-v2only { display: block; }' % P)
    css.append('%s .mod-pedal-input, %s .mod-pedal-output { top: 150px; }' % (P, P))
    with open(os.path.join(out, 'stylesheet-noamp.css'), 'w') as f:
        f.write('\n'.join(css) + '\n')

    # ---- template ----
    def knob_div(sym, name, extra=''):
        return ('    <div class="nalr-knob nalr-%s%s" title="%s" mod-role="input-control-port" '
                'mod-port-symbol="%s"></div>' % (sym, extra, name, sym))
    html = ['<div class="mod-pedal nalr{{{cns}}}">',
            '    <div mod-role="drag-handle" class="mod-drag-handle"></div>',
            knob_div('level', 'Level'), knob_div('blend', 'Blend'), knob_div('treble', 'Treble'),
            knob_div('bass', 'Bass'), knob_div('drive', 'Drive'), knob_div('presence', 'Presence'),
            knob_div('mid', 'Mid', ' nalr-v2only'),
            '    <div class="nalr-btn nalr-mid_shift nalr-v2only" title="Mid Shift" mod-widget="switch" '
            'mod-role="input-control-port" mod-port-symbol="mid_shift"></div>',
            '    <div class="nalr-btn nalr-bass_shift nalr-v2only" title="Bass Shift" mod-widget="switch" '
            'mod-role="input-control-port" mod-port-symbol="bass_shift"></div>',
            '    <div class="nalr-val-mid_shift nalr-v2only"></div>',
            '    <div class="nalr-val-bass_shift nalr-v2only"></div>',
            '    <div class="nalr-sel"></div>']
    for n, lab in enumerate(('V1 Early', 'V1 Late', 'V2')):
        html.append('    <div class="nalr-zone z%d" title="%s" nalr-rev="revision" nalr-val="%d"></div>' % (n, lab, n))
    html += ['    <div class="nalr-led" mod-role="bypass-light"></div>',
             '    <div class="nalr-foot" title="Bypass" mod-role="bypass"></div>',
             '    <div class="nalr-credit" title="Ported to MOD Devices by HLG Audio Labs"></div>',
             '    <div class="mod-pedal-input">',
             '        {{#effect.ports.audio.input}}',
             '        <div class="mod-input mod-input-disconnected" title="{{name}}" mod-role="input-audio-port" mod-port-symbol="{{symbol}}">',
             '            <div class="mod-pedal-input-image"></div>',
             '        </div>',
             '        {{/effect.ports.audio.input}}',
             '    </div>',
             '    <div class="mod-pedal-output">',
             '        {{#effect.ports.audio.output}}',
             '        <div class="mod-output mod-output-disconnected" title="{{name}}" mod-role="output-audio-port" mod-port-symbol="{{symbol}}">',
             '            <div class="mod-pedal-output-image"></div>',
             '        </div>',
             '        {{/effect.ports.audio.output}}',
             '    </div>',
             '</div>']
    with open(os.path.join(out, 'icon-noamp.html'), 'w') as f:
        f.write('\n'.join(html) + '\n')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'bundle/noamp-lrdi.lv2')
