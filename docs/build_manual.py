import os
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.enums import TA_LEFT
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph, Spacer, Image,
                                Table, TableStyle, PageBreak, NextPageTemplate, CondPageBreak, KeepTogether)
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont

HERE = os.path.dirname(os.path.abspath(__file__))
F = "/usr/share/fonts/truetype/dejavu/"
pdfmetrics.registerFont(TTFont("Body", F + "DejaVuSans.ttf"))
pdfmetrics.registerFont(TTFont("BodyB", F + "DejaVuSans-Bold.ttf"))
pdfmetrics.registerFont(TTFont("BodyI", F + "DejaVuSans-Oblique.ttf"))
pdfmetrics.registerFontFamily("Body", normal="Body", bold="BodyB", italic="BodyI", boldItalic="BodyB")

VERSION = "2.2"
ACCENT = colors.HexColor("#a5631b")
INK = colors.HexColor("#2a2927")
GREY = colors.HexColor("#6b6863")
LIGHT = colors.HexColor("#efede8")

body = ParagraphStyle("body", fontName="Body", fontSize=10.5, leading=15.5, textColor=INK, spaceAfter=7, alignment=TA_LEFT)
small = ParagraphStyle("small", parent=body, fontSize=9, leading=12.5, textColor=GREY)
h1 = ParagraphStyle("h1", fontName="BodyB", fontSize=19, leading=24, textColor=INK, spaceBefore=4, spaceAfter=10)
h2 = ParagraphStyle("h2", fontName="BodyB", fontSize=13, leading=17, textColor=ACCENT, spaceBefore=12, spaceAfter=5)
cell = ParagraphStyle("cell", parent=body, fontSize=9, leading=12, spaceAfter=0)
cellb = ParagraphStyle("cellb", parent=cell, fontName="BodyB")
note = ParagraphStyle("note", parent=body, fontSize=9.8, leading=14, backColor=LIGHT, borderPadding=(8, 10, 8, 10),
                      leftIndent=10, rightIndent=10, spaceBefore=6, spaceAfter=12)

from reportlab.lib.utils import ImageReader
_w, _h = ImageReader(os.path.join(HERE, "interface.png")).getSize()
IMG_RATIO = _h / _w

S = []
P = lambda t, st=body: S.append(Paragraph(t, st))


def table(rows, widths):
    data = [[Paragraph(c, cellb if i == 0 else cell) for c in r] for i, r in enumerate(rows)]
    t = Table(data, colWidths=widths, repeatRows=1)
    t.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#e6e2da")),
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LINEBELOW", (0, 0), (-1, -1), 0.4, colors.HexColor("#d5d2cc")),
        ("TOPPADDING", (0, 0), (-1, -1), 5), ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
        ("LEFTPADDING", (0, 0), (-1, -1), 6), ("RIGHTPADDING", (0, 0), (-1, -1), 6),
    ]))
    S.append(t)
    S.append(Spacer(1, 10))


# ------------------------------------------------------------------ cover
S.append(Spacer(1, 70 * mm))
S.append(Paragraph("UNRING", ParagraphStyle("c1", fontName="BodyB", fontSize=38, leading=44, textColor=INK)))
S.append(Paragraph("Dietcoke audio", ParagraphStyle("c2", fontName="Body", fontSize=18, leading=26, textColor=ACCENT)))
S.append(Spacer(1, 8))
S.append(Paragraph("Manuel d'utilisation — version " + VERSION, ParagraphStyle("c3", fontName="Body", fontSize=14, leading=20, textColor=GREY)))
S.append(Spacer(1, 18))
S.append(Paragraph("Suppresseur de résonances pour le mixage et le mastering :<br/>"
                   "il baisse ce qui dépasse, seulement pendant que ça dépasse.<br/>"
                   "VST3 (Windows, macOS) et AU (macOS).",
                   ParagraphStyle("c4", parent=body, fontSize=11, leading=16, textColor=GREY)))
S.append(NextPageTemplate("main"))
S.append(PageBreak())

# ------------------------------------------------------------------ 1
P("1. À quoi sert Unring", h1)
P("Un sifflement de micro, une caisse claire qui sonne, une voix nasale, un synthé qui perce : ce sont des fréquences qui "
  "dépassent de leurs voisines. Un égaliseur fixe les baisse tout le temps, même quand elles ne gênent pas. Unring les "
  "surveille et ne les baisse <b>que pendant qu'elles dépassent</b>, d'autant plus qu'elles dépassent.")
P("Deux modes. <b>Étroit</b> vise les résonances fines. <b>Large</b> est une cloche dynamique qui suit les bosses du timbre "
  "et les ramène vers la courbe du son.")
P("Quoi qu'il arrive, Unring ne retire jamais plus que la valeur de Profondeur, et rien n'est réduit sous −60 dBFS RMS : "
  "les fins de notes et les silences restent intacts.", note)

# ------------------------------------------------------------------ 2
P("2. Installation", h1)
P("<b>Windows.</b> Copiez <i>Unring.vst3</i> dans <i>C:\\Program Files\\Common Files\\VST3</i>, puis relancez le scan des "
  "plugins de votre DAW.")
P("<b>macOS.</b> Copiez <i>Unring.vst3</i> dans <i>/Library/Audio/Plug-Ins/VST3</i> et <i>Unring.component</i> (Audio Unit, "
  "pour Logic) dans <i>/Library/Audio/Plug-Ins/Components</i>. Les plugins sont universels (Apple Silicon et Intel).")
P("Le plugin n'est pas notarié par Apple. Si macOS le bloque, ouvrez le Terminal et retirez la mise en quarantaine :<br/>"
  "<font name='Body' size='9'>xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Unring.vst3</font><br/>"
  "<font name='Body' size='9'>xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/Components/Unring.component</font>", note)
P("Unring fonctionne en stéréo, à toutes les fréquences d'échantillonnage courantes. Il apparaît sous le nom <b>Unring</b>, "
  "fabricant <b>Dietcoke audio</b>. Le moteur direct n'ajoute aucune latence ; le moteur spectral "
  "en ajoute environ 43 ms à 48 kHz, compensées par le DAW.")

# ------------------------------------------------------------------ 3
P("3. Prise en main en une minute", h1)
P("<b>1.</b> Choisissez le <b>mode</b> : étroit pour un sifflement ou une note qui dépasse, large pour un son dur, nasal ou "
  "caverneux.")
P("<b>2.</b> Placez les deux poignées de la <b>plage</b> autour de la zone gênante. Les <b>bandes rouges</b> signalent ce qui "
  "dépasse souvent : un double-clic sur l'une d'elles y cale la plage.")
P("<b>3.</b> Regardez la <b>réduction</b> : elle descend du haut de l'écran, avec son échelle en dB à droite. Le panneau de "
  "droite donne la valeur la plus forte à l'instant, sa fréquence, et le maximum atteint.")
P("<b>4.</b> Montez <b>Sensibilité</b> jusqu'à ce que la gêne disparaisse. En mastering, 1 à 3 dB par moments suffisent ; "
  "sur une piste seule, 3 à 8 dB.")
P("<b>5.</b> Écoutez <b>Delta</b> : vous devez entendre la résonance, pas le corps du son. Si vous reconnaissez la musique, "
  "baissez Sensibilité ou resserrez la plage.")
S.append(Spacer(1, 6))
S.append(Image(os.path.join(HERE, "interface.png"), width=170 * mm, height=170 * mm * IMG_RATIO))
P("L'interface d'Unring en mode étroit, sur une résonance à 6,3 kHz.", small)

# ------------------------------------------------------------------ 4
S.append(CondPageBreak(60 * mm))
P("4. Comment ça marche", h1)
P("Étroit", h2)
P("Chaque fréquence est comparée deux fois : à la moyenne du spectre autour d'elle, et aux pics voisins. Elle n'est baissée "
  "que si elle dépasse des deux. C'est ce qui permet de laisser en place les harmoniques d'une note seule : elles sont hautes, "
  "mais elles ont des voisines de même taille.")
P("Parmi ce qui dépasse, Unring ne garde que <b>les fréquences qui ressortent le plus</b>, trois au maximum, espacées d'au moins un tiers d'octave. "
  "Il les choisit sur environ une seconde d'écoute : une résonance qui revient est retenue, une note de passage ne l'est pas. "
  "Chacune reçoit un creux arrondi, aussi profond que le dépassement du moment. Le reste de la plage n'est pas touché.")
P("Large", h2)
P("La même comparaison, avec une bande d'un tiers d'octave au lieu d'une fréquence fine. Unring pose <b>une seule</b> cloche large, sur la zone qui "
  "ressort le plus, et la creuse selon le son. Un pic fin ne la déclenche presque pas : c'est le travail du mode étroit.")
P("Ring : le temps laissé à l'attaque", h2)
P("La réduction s'installe pendant la durée <b>Ring</b>. À 30 ms, le claquement d'une caisse claire passe et la note qui suit est "
  "contenue. Plus court, Unring agit dès l'attaque. Plus long, il ne vise que ce qui traîne.")
S.append(CondPageBreak(35 * mm))
P("Release : le relâchement", h2)
P("Quand la résonance faiblit, la réduction se relâche pendant la durée <b>Release</b>, donnée à 3 kHz : plus longue en dessous, "
  "plus courte au-dessus. À 200 ms, elle tient d'une note à l'autre au lieu de pomper. Plus longue, elle retient aussi un peu plus "
  "l'attaque suivante à cette fréquence.")
P("Juger comme on entend", h2)
P("L'oreille est la plus sensible entre 2,5 et 4 kHz : une petite bosse y siffle alors qu'elle paraît anodine à l'écran. Unring en tient "
  "compte tout seul, d'après la courbe d'isosonie standard (ISO 226) : dans cette zone, le seuil est plus bas d'environ 2 dB en étroit, et la fréquence passe "
  "avant une bosse un peu plus haute mais moins gênante vers 8 kHz.")
P("Un seuil qui s'adapte au son", h2)
P("En étroit, Unring mesure en continu à quel point le son est accidenté. Sur une guitare saturée ou un métal plein de résonances, le seuil monte, "
  "jusqu'à 3 dB : ces résonances font partie du timbre, et seul ce qui en sort est traité. Sur un son lisse, il descend un peu.")
P("Direct ou spectral", h2)
P("<b>Direct</b> pose des cloches d'égaliseur dynamiques : aucune latence, attaques intactes. Il réagit environ 20 ms après le son, et tient donc moins bien "
  "les sifflements très courts. <b>Spectral</b> agit au bon moment, au prix de la latence. Diffuser l'utilise toujours.")
P("Couper ou diffuser", h2)
P("<b>Couper</b> baisse ce qui dépasse. <b>Diffuser</b> le réinjecte avec une phase aléatoire : la résonance perd sa netteté, "
  "mais l'énergie reste. En mastering, préférez Couper.")
P("Unring et Tame", h2)
P("Unring corrige une fréquence ou une bosse qui dépasse du reste. Tame limite l'énergie de tout l'aigu quand elle passe un "
  "seuil. Pour un aigu dur à cause d'une fréquence précise : Unring. Pour un aigu globalement trop fort par moments : Tame.", note)

# ------------------------------------------------------------------ 5
S.append(CondPageBreak(90 * mm))
P("5. Référence des réglages", h1)
table([
    ["Réglage", "Plage", "Rôle"],
    ["Mode", "Étroit (défaut), Large", "Résonances fines, ou cloche dynamique large sur les bosses du timbre."],
    ["Canaux", "Stéréo (défaut), Mid, Side, M+S", "Stéréo liée, centre seul, côtés seuls, ou centre et côtés chacun avec sa détection."],
    ["Plage", "20 Hz à 20 kHz (défaut 2,5 à 12 kHz)", "Zone traitée, réglée par les poignées. Glissez l'intérieur pour la déplacer."],
    ["Sensibilité", "0 à 100 % (défaut 50 %)", "À partir de quand une fréquence est jugée gênante. En étroit : elle doit dépasser d'environ 12 dB à 0 %, 4 dB à 50 %."],
    ["Ring", "10 à 500 ms (défaut 30 ms)", "Temps que met la réduction à s'installer."],
    ["Release", "40 à 500 ms (défaut 200 ms)", "Temps que met la réduction à se relâcher, à 3 kHz. À 40 ms, il est le même partout."],
    ["Profondeur", "0 à 24 dB (défaut 9 dB)", "Réduction maximale. Au-delà de 12 dB, l'échelle de l'écran passe à 24 dB."],
    ["Ce qui dépasse", "Couper (défaut), Diffuser", "Baissé, ou réinjecté avec une phase aléatoire."],
    ["Moteur", "Direct (défaut), Spectral", "Sans latence, ou plus précis sur les sons très courts."],
    ["Delta", "Marche / arrêt", "N'écoute que ce qui est retiré."],
    ["Bypass", "Marche / arrêt", "Signal d'origine, latence compensée et sans clic."],
    ["Tips", "Marche / arrêt", "Affiche les info-bulles au survol des réglages."],
], [28 * mm, 46 * mm, 96 * mm])

# ------------------------------------------------------------------ 6
P("6. Lire l'écran", h1)
P("En blanc, en bas, le spectre du son. En framboise, depuis le haut, la réduction en cours : plus elle descend, plus la fréquence "
  "est baissée. Les traits horizontaux donnent les dB. Dans le panneau de droite, une LED vaut environ 1,5 dB ; un clic remet le maximum à zéro.")
P("Les <b>bandes rouges</b> marquent les fréquences qui dépassent souvent, sur trois secondes. Une bande qui reste tout le morceau "
  "est une résonance de prise ou de pièce ; des bandes qui bougent avec les notes sont de la musique.")

# ------------------------------------------------------------------ 7
S.append(CondPageBreak(70 * mm))
P("7. Recettes", h1)
table([
    ["Situation", "Réglages", "Conseil"],
    ["Master dur dans le haut-médium", "Large, plage 2 à 6 kHz, Sensibilité 60 %, Profondeur 3 dB", "Visez 1 à 2 dB par moments."],
    ["Sifflement ou synthé qui perce", "Étroit, double-clic sur la bande rouge, Profondeur 9 dB", "Réglages par défaut."],
    ["Ring de caisse claire", "Étroit, plage autour du ring, Ring 60 ms", "Le claquement passe, la note est raccourcie."],
    ["Voix nasale", "Large, plage 500 Hz à 2 kHz, Profondeur 4 à 6 dB", "Le timbre reste, la bosse baisse."],
    ["Sibilantes", "Large, Spectral, plage 4,5 à 10 kHz, Ring 10 ms", "Pour un vrai travail de de-esser, utilisez Tame en Cloche."],
    ["Côtés trop sifflants", "Étroit, Canaux Side", "Le centre reste intact. Utile avant une gravure vinyle."],
], [40 * mm, 70 * mm, 60 * mm])

# ------------------------------------------------------------------ 8
S.append(CondPageBreak(90 * mm))
P("8. Caractéristiques techniques", h1)
table([
    ["Élément", "Valeur"],
    ["Formats", "VST3 (Windows, macOS universel), AU (macOS universel)"],
    ["Canaux", "Stéréo (Stéréo liée, Mid, Side, M+S), traitement en mid/side"],
    ["Moteur", "Analyse spectrale (STFT, fenêtres de Hann, recouvrement ×4). Réduction par cloches dynamiques à phase minimale (direct) ou par resynthèse (spectral)"],
    ["Latence", "Direct : aucune. Spectral : 2048 échantillons (4096 au-delà de 64 kHz), soit environ 43 ms à 48 kHz, compensée par le DAW"],
    ["Seuil de silence", "Aucune réduction sous −60 dBFS RMS (le son reste retardé)"],
    ["Réduction", "Toujours plafonnée à Profondeur (0 à 24 dB)"],
    ["Validation", "Testé à chaque compilation : tests du moteur, pluginval (Windows et macOS) et validation Audio Unit d'Apple"],
], [44 * mm, 126 * mm])

# ------------------------------------------------------------------ 9
P("9. Questions fréquentes", h1)
P("<b>Unring ne fait rien.</b> Vérifiez que la plage couvre la zone gênante, puis montez Sensibilité. Si rien ne dépasse, "
  "ne rien faire est le comportement voulu.")
P("<b>Le son devient terne.</b> Baissez Sensibilité ou Profondeur, ou resserrez la plage.")
P("<b>Les attaques perdent du mordant.</b> Allongez Ring, ou raccourcissez Release.")
P("<b>Ça pompe.</b> Allongez Release, ou baissez Profondeur.")
P("<b>Un projet fait avec une version 2.1 ou plus ancienne ?</b> Il s'ouvre avec le moteur spectral, Release à 40 ms et l'ancienne détection : le son ne change pas. Pour la nouvelle, chargez une nouvelle instance.")
P("<b>Où sont passés les détecteurs Ring, De-ess et Tame ?</b> Ils sont remplacés depuis la version 2.0 par une seule détection, "
  "en étroit ou en large. Un ancien projet s'ouvre avec les nouveaux réglages par défaut pour le mode et la sensibilité : réécoutez-le.")
P("<b>Un sifflement très court passe encore.</b> Passez en Spectral, ou baissez Ring.")
S.append(Spacer(1, 16))
P("Unring " + VERSION + " — Dietcoke audio, Bruxelles.", small)


# ------------------------------------------------------------------ page decoration
def cover(c, d):
    c.saveState()
    c.setFillColor(colors.HexColor("#1b1b1d"))
    c.rect(0, A4[1] - 52 * mm, A4[0], 52 * mm, fill=1, stroke=0)
    c.setFillColor(colors.HexColor("#e9a43f"))
    c.rect(0, A4[1] - 54 * mm, A4[0], 2 * mm, fill=1, stroke=0)
    c.restoreState()


def page(c, d):
    c.saveState()
    c.setFont("Body", 8.5)
    c.setFillColor(GREY)
    c.drawString(20 * mm, 12 * mm, "Unring — Manuel")
    c.drawRightString(A4[0] - 20 * mm, 12 * mm, str(d.page))
    c.setStrokeColor(colors.HexColor("#d5d2cc"))
    c.setLineWidth(0.5)
    c.line(20 * mm, 16 * mm, A4[0] - 20 * mm, 16 * mm)
    c.restoreState()


doc = BaseDocTemplate(os.path.join(HERE, "Unring_Manuel.pdf"), pagesize=A4,
                      leftMargin=20 * mm, rightMargin=20 * mm, topMargin=20 * mm, bottomMargin=22 * mm,
                      title="Unring — Manuel", author="Dietcoke audio")
fr = Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="f")
doc.addPageTemplates([PageTemplate(id="cover", frames=[fr], onPage=cover),
                      PageTemplate(id="main", frames=[fr], onPage=page)])
doc.build(S)
print("ok")
