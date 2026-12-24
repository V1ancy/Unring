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

VERSION = "1.2"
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
S.append(Paragraph("Suppresseur de résonances qui ne rend pas le son sans vie :<br/>"
                   "les résonances sont jugées à leur durée, pas seulement à leur hauteur.<br/>"
                   "VST3 (Windows, macOS) et AU (macOS).",
                   ParagraphStyle("c4", parent=body, fontSize=11, leading=16, textColor=GREY)))
S.append(NextPageTemplate("main"))
S.append(PageBreak())

# ------------------------------------------------------------------ 1
P("1. À quoi sert Unring", h1)
P("Les suppresseurs de résonances classiques baissent tout pic qui dépasse de ses voisins. C'est efficace, mais une partie "
  "de ces pics fait le caractère d'un son : le claquement d'une caisse claire, le baffle d'un kick, le timbre d'une voix. "
  "Les raboter rend le son propre mais sans vie.")
P("Unring part d'une autre idée : une résonance gênante est une résonance qui <b>traîne</b>. Un pic peut sonner librement "
  "sur l'attaque ; s'il continue au-delà du temps choisi, Unring le réduit progressivement. Le caractère bref reste, ce qui "
  "sonne trop longtemps (mode de pièce, sifflement de micro, ring de caisse claire) est calmé. Deux autres détecteurs "
  "complètent le premier : un de-esser spectral et une correction lente des bosses larges du timbre.")
P("Quoi qu'il arrive, Unring ne retire jamais plus que la valeur de Depth, et rien n'est réduit sous −60 dBFS RMS : "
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
  "fabricant <b>Dietcoke audio</b>. Sa latence (environ 43 ms à 48 kHz) est compensée par le DAW : utilisez-le au mixage "
  "et au mastering, pas pour jouer en direct.")

# ------------------------------------------------------------------ 3
P("3. Prise en main en une minute", h1)
P("<b>1.</b> Choisissez le <b>Détecteur</b> selon le problème : Ring pour ce qui résonne trop longtemps, De-ess pour les "
  "sifflantes, Tame pour un timbre qui « honke » ou durcit dans une zone large.")
P("<b>2.</b> Choisissez la <b>Source</b> : Mix pour un mix ou un bus, Solo pour une voix ou un instrument seul.")
P("<b>3.</b> Lancez la lecture et regardez le spectre : les <b>zones rouges</b> sont les fréquences qui résonnent souvent "
  "trop longtemps. Double-cliquez sur l'une d'elles pour y caler la plage traitée, ou réglez la plage avec les poignées bleues.")
P("<b>4.</b> Réglez le bouton contextuel (Ring, Threshold ou Speed selon le détecteur) et la profondeur maximale <b>Depth</b>. "
  "La réduction en cours apparaît en ambre, depuis le haut du spectre.")
P("<b>5.</b> Écoutez <b>Delta</b> : vous devez entendre la résonance, le honk ou la sifflante, pas le corps du son. Si le "
  "Delta contient de la musique reconnaissable, réduisez Depth ou resserrez la plage.")
S.append(Spacer(1, 6))
S.append(Image(os.path.join(HERE, "interface.png"), width=170 * mm, height=170 * mm * 580 / 920))
P("L'interface d'Unring en mode Ring, avec une zone rouge repérée vers 6,3 kHz.", small)

# ------------------------------------------------------------------ 4
S.append(CondPageBreak(60 * mm))
P("4. Les trois détecteurs", h1)
P("Ring : la durée des résonances", h2)
P("Chaque fréquence de la plage est comparée à son contexte (voir Source). Quand un pic dépasse, il a d'abord le droit de "
  "sonner librement : c'est l'attaque. Ensuite, cette tolérance diminue de 20 dB à chaque durée Ring. Avec Ring à 60 ms, "
  "un pic qui tient 60 ms au-dessus de son contexte a déjà perdu 20 dB de marge, dans la limite de Depth. Un claquement "
  "bref passe donc intact, une résonance qui s'installe est contenue.")
P("De-ess : les sifflantes", h2)
P("L'énergie de la plage est comparée à celle du reste du spectre. Quand elle domine au-delà du seuil (Threshold), toute la "
  "plage est baissée jusqu'à revenir au seuil. Réglez la plage vers 4,5 à 10 kHz selon la voix. Un peu de Diffuse adoucit "
  "les sifflantes sans donner de zézaiement.")
S.append(CondPageBreak(35 * mm))
P("Tame : les bosses larges du timbre", h2)
P("Le spectre est suivi à la vitesse Speed, lente par défaut. Il est comparé à la propre courbe de la source, lissée sur une octave "
  "et demie : seules les bosses larges qui dépassent de cette courbe sont corrigées (honk dans le médium, dureté vers "
  "3 kHz). La pente générale et le caractère restent, contrairement à une correction vers une courbe cible générique. "
  "Tame ne touche pas les résonances étroites, qui relèvent du mode Ring.")
P("Le détecteur Tame d'Unring corrige le <i>timbre</i> lentement, sur une large bande et dans tout le spectre. Le plugin Tame "
  "limite l'<i>énergie des aigus</i> en quelques millisecondes. Ce sont deux outils différents, qui se complètent.", note)

P("Source : Mix ou Solo", h2)
P("En <b>Mix</b>, chaque fréquence est comparée à la moyenne de sa bande : c'est le bon réglage dès que plusieurs sons jouent "
  "en même temps. En <b>Solo</b>, chaque pic est comparé aux pics voisins : sur une voix ou un instrument seul, les harmoniques "
  "ne sont plus prises pour des résonances, et seule celle qui dépasse des autres est traitée. Source agit sur Ring et sur "
  "les zones rouges. Dans les deux cas, les fréquences vides (au-dessus de la coupure d'un MP3 ou d'un sample filtré) sont "
  "exclues des comparaisons.")
P("Cut ou Diffuse", h2)
P("Ce qui dépasse peut être simplement atténué (<b>Cut</b>), ou réinjecté avec une phase aléatoire (<b>Diffuse</b>). Diffuse "
  "émousse une résonance tonale sans retirer d'énergie : le son garde sa densité, mais le sifflement ou le ring perd sa "
  "netteté. Entre les deux, le fader mélange les deux comportements.")

# ------------------------------------------------------------------ 5
S.append(CondPageBreak(90 * mm))
P("5. Référence des réglages", h1)
table([
    ["Réglage", "Plage", "Rôle"],
    ["Détecteur", "Ring (défaut), De-ess, Tame", "Type de problème traité. Le bouton contextuel change avec lui."],
    ["Source", "Mix (défaut), Solo", "Contexte de comparaison : moyenne de la bande ou pics voisins."],
    ["Canaux", "Stéréo (défaut), Mid, Side, M+S", "Stéréo liée, centre seul, côtés seuls, ou centre et côtés chacun avec sa détection."],
    ["Plage", "20 Hz à 20 kHz (défaut 2,5 à 12 kHz)", "Zone traitée, réglée par les poignées bleues ; glissez l'intérieur pour la déplacer, "
                                                   "double-cliquez sur une zone rouge pour y caler la plage."],
    ["Ring", "10 à 500 ms (défaut 60 ms)", "Mode Ring : durée avant qu'une résonance perde 20 dB de marge. Court : plus sec. Long : ne vise que ce qui traîne vraiment."],
    ["Threshold", "−30 à +10 dB (défaut −8 dB)", "Mode De-ess : niveau de la plage par rapport au reste du spectre au-delà duquel le de-esser agit."],
    ["Speed", "30 à 3000 ms (défaut 800 ms)", "Mode Tame : vitesse de suivi du timbre. Lent : stable comme un EQ. Rapide : suit le jeu note à note ; 30 à 60 ms : coup par coup sur du percussif."],
    ["Depth", "0 à 24 dB (défaut 9 dB)", "Réduction maximale, quel que soit le détecteur. Double-clic : valeur par défaut."],
    ["Cut / Diffuse", "0 à 100 % (défaut Cut)", "Excès atténué, réinjecté avec une phase aléatoire, ou un mélange."],
    ["Delta", "Marche / arrêt", "N'écoute que ce qui est retiré."],
    ["Bypass", "Marche / arrêt", "Signal d'origine, latence compensée et sans clic."],
    ["Tips", "Marche / arrêt", "Affiche les info-bulles au survol des réglages."],
], [28 * mm, 46 * mm, 96 * mm])

# ------------------------------------------------------------------ 6
P("6. Lire le spectre", h1)
P("La courbe crème est le spectre du signal. La zone bleue, délimitée par deux poignées, est la plage traitée ; ses limites "
  "s'affichent en haut à droite. La réduction en cours est tracée en ambre depuis le haut : plus la trace descend, plus "
  "Unring réduit à cette fréquence.")
P("Les <b>zones rouges</b> marquent les fréquences qui résonnent souvent plus longtemps que le temps Ring, en moyenne sur "
  "trois secondes. Elles servent de guide : une zone rouge stable sur toute la durée d'un morceau indique une résonance "
  "de prise ou de pièce ; des zones qui changent avec les notes sont souvent des harmoniques, à traiter plutôt en Source Solo. "
  "Le nom de la zone la plus marquée s'affiche en haut à gauche.")

# ------------------------------------------------------------------ 7
S.append(CondPageBreak(70 * mm))
P("7. Recettes", h1)
table([
    ["Situation", "Réglages", "Conseil"],
    ["Ring de caisse claire", "Ring, Mix, plage autour du ring, Ring 60 à 120 ms, Depth 9 dB", "Le claquement passe, la note qui traîne est raccourcie."],
    ["Mode de pièce sur une voix", "Ring, Solo, double-clic sur la zone rouge, Ring 100 ms", "Solo évite de traiter les harmoniques de la voix."],
    ["Sifflantes", "De-ess, plage 4,5 à 10 kHz, Threshold −8 dB, un peu de Diffuse", "Baissez Threshold jusqu'à ce que le Delta ne contienne que les « s »."],
    ["Voix nasale ou honk", "Tame, plage 500 Hz à 2 kHz, Speed 800 ms, Depth 4 à 6 dB", "Correction lente, comme un EQ qui s'adapte."],
    ["Batterie ou mix percussif agressif", "Tame, Mix, plage 2,5 à 8 kHz, Speed 30 à 50 ms, Depth 3 à 7 dB", "Réagit à chaque coup au lieu de corriger en moyenne."],
    ["Master dur dans le haut-médium", "Tame, Mix, plage 2 à 6 kHz, Speed 1500 ms, Depth 3 dB", "Léger, en mastering. Pour l'énergie des aigus, préférez le plugin Tame."],
    ["Côtés trop sifflants", "De-ess, Canaux Side", "Le centre reste intact. Utile avant une gravure vinyle."],
], [36 * mm, 70 * mm, 64 * mm])

# ------------------------------------------------------------------ 8
S.append(CondPageBreak(90 * mm))
P("8. Caractéristiques techniques", h1)
table([
    ["Élément", "Valeur"],
    ["Formats", "VST3 (Windows, macOS universel), AU (macOS universel)"],
    ["Canaux", "Stéréo (Stéréo liée, Mid, Side, M+S), traitement en mid/side"],
    ["Moteur", "Analyse et resynthèse spectrales (STFT), fenêtres de Hann, recouvrement ×4"],
    ["Latence", "2048 échantillons (4096 au-delà de 64 kHz), soit environ 43 ms à 48 kHz, compensée par le DAW"],
    ["Seuil de silence", "Aucune réduction sous −60 dBFS RMS (le son reste retardé)"],
    ["Réduction", "Toujours plafonnée à Depth (0 à 24 dB)"],
    ["Validation", "Testé à chaque compilation : tests du moteur, pluginval (Windows et macOS) et validation Audio Unit d'Apple"],
], [44 * mm, 126 * mm])

# ------------------------------------------------------------------ 9
P("9. Questions fréquentes", h1)
P("<b>Unring ne fait rien.</b> Vérifiez que la plage couvre la zone gênante et que le signal dépasse −60 dBFS RMS. En Ring, "
  "raccourcissez le temps Ring ; en De-ess, baissez Threshold.")
P("<b>Le son devient terne ou sans vie.</b> Depth est trop élevé ou la plage trop large. Réduisez Depth, resserrez la plage "
  "sur la zone rouge, ou allongez Ring pour ne viser que ce qui traîne vraiment.")
P("<b>Les harmoniques d'une voix sont traitées.</b> Passez Source en Solo.")
P("<b>Les sifflantes zozotent.</b> Montez un peu Threshold et ajoutez du Diffuse plutôt que de couper plus fort.")
P("<b>Pourquoi tant de latence ?</b> Une analyse spectrale fine des résonances a besoin de fenêtres longues. Le DAW la compense ; "
  "pour jouer en direct, désactivez Unring.")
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
