// OldSchoolBox MKII: hardware-style reference manual template (Typst)
// Used by scripts/generate_manuals.py via: pandoc --pdf-engine=typst --template=scripts/manual_template.typ

#let accent = rgb("#111318")
#let highlight = rgb("#0f766e")
#let ink = rgb("#18181b")
#let muted = rgb("#52525b")
#let rule_col = rgb("#d4d4d8")
#let zebra = rgb("#f4f5f7")
#let code_bg = rgb("#f1f3f5")
#let horizontalrule = line(length: 100%, stroke: 0.45pt + rule_col)
// pandoc 3.2+ writes a thematic break as #divider(), older pandoc as #horizontalrule
#let divider() = horizontalrule
// pandoc 3.2+ writes a block quote as #quote(block: true)[...], older pandoc (3.1.3 in the
// ubuntu-24.04 archive) as #blockquote[...]: both render the same quote block
#let blockquote(body) = quote(block: true, body)

#let doc_title = [$title$]
#let doc_subtitle = [$subtitle$]
#let doc_version = [$version$]
#let doc_author = [$author$]
#let doc_date = [$date$]
#let doc_toc_title = [$toc_title$]
#let doc_cover_img = "$cover_image$"
#let doc_spec_strip = [$spec_strip$]
#let is_it = "$lang$" == "it"
#let lbl(en, it_) = if is_it { it_ } else { en }

#set document(title: [$title$], author: "$author$")

#set page(
  paper: "a4",
  margin: (top: 2.1cm, bottom: 2.0cm, left: 1.7cm, right: 1.7cm),
  header: context {
    if counter(page).get().first() > 1 [
      #set text(size: 7.5pt, fill: muted, tracking: 0.06em)
      #grid(
        columns: (1fr, auto),
        align: (left, right),
        upper[#doc_title],
        [v#doc_version],
      )
      #v(-4pt)
      #line(length: 100%, stroke: 0.4pt + rule_col)
    ]
  },
  footer: context {
    if counter(page).get().first() > 1 [
      #line(length: 100%, stroke: 0.4pt + rule_col)
      #v(-4pt)
      #set text(size: 7.5pt, fill: muted)
      #grid(
        columns: (1fr, auto),
        align: (left, right),
        [#doc_author],
        [#counter(page).display("1 / 1", both: true)],
      )
    ]
  }
)

#set text(
  font: ("Helvetica Neue", "Inter", "Liberation Sans", "DejaVu Sans"),
  size: 9.2pt,
  fill: ink,
  lang: "$lang$",
)

#set par(leading: 0.58em, justify: false)

#show heading.where(level: 1): it => {
  v(14pt, weak: true)
  block(breakable: false, width: 100%)[
    #set text(size: 13.5pt, weight: "bold", fill: accent)
    #it.body
    #v(2pt)
    #line(length: 100%, stroke: 1.1pt + accent)
  ]
  v(5pt, weak: true)
}

#show heading.where(level: 2): it => {
  v(11pt, weak: true)
  block(breakable: false)[
    #set text(size: 10.8pt, weight: "bold", fill: highlight)
    #it.body
  ]
  v(4pt, weak: true)
}

#show heading.where(level: 3): it => {
  v(8pt, weak: true)
  block(breakable: false)[
    #set text(size: 9.6pt, weight: "bold", fill: accent)
    #it.body
  ]
  v(2pt, weak: true)
}

#show raw.where(block: false): it => box(
  fill: code_bg,
  inset: (x: 3pt, y: 1.2pt),
  outset: (y: 1pt),
  radius: 2pt,
  text(font: ("Menlo", "JetBrains Mono", "DejaVu Sans Mono"), size: 8.1pt, fill: accent, it)
)

#show raw.where(block: true): it => block(
  width: 100%,
  fill: rgb("#111318"),
  inset: (x: 10pt, y: 8pt),
  radius: 4pt,
  stroke: (left: 2.5pt + highlight),
  text(font: ("Menlo", "JetBrains Mono", "DejaVu Sans Mono"), size: 7.6pt, fill: rgb("#e4e4e7"), it)
)

#set table(
  align: left,
  stroke: (x: none, y: 0.35pt + rule_col),
  inset: (x: 5pt, y: 3.8pt),
  fill: (_, y) => if y == 0 { accent } else if calc.odd(y) { white } else { zebra },
)

// pandoc wraps every table in align(center); keep the cell text left-aligned unless a column says otherwise
#show table: set align(left)
#show figure.where(kind: table): set block(breakable: true)
#show outline.entry: set block(spacing: 0.5em)

#show table.cell.where(y: 0): set text(fill: white, weight: "bold", size: 8.2pt)
#show table.cell: set text(size: 8.1pt)

#show link: it => text(fill: highlight, it)

// Cover page
#page(margin: (top: 0cm, bottom: 1.6cm, left: 0cm, right: 0cm), header: none, footer: none)[
  #block(width: 100%, fill: accent, inset: (x: 1.8cm, top: 1.9cm, bottom: 1.5cm))[
    #set text(fill: white)
    #text(size: 8.5pt, tracking: 0.18em, fill: rgb("#5eead4"), weight: "bold")[#upper(lbl("Hardware reference manual", "Manuale di riferimento hardware")) | v#doc_version]
    #v(8pt)
    #text(size: 28pt, weight: "bold", tracking: -0.02em)[#doc_title]
    #v(5pt)
    #text(size: 11.5pt, fill: rgb("#d4d4d8"))[#doc_subtitle]
    #v(14pt)
    #line(length: 100%, stroke: 0.6pt + rgb("#27272a"))
    #v(8pt)
    #text(size: 8.2pt, fill: rgb("#a1a1aa"), tracking: 0.04em)[#doc_spec_strip]
  ]

  #v(1.1cm)
  #pad(x: 1.6cm)[
    #if doc_cover_img != "" [
      #block(
        width: 100%,
        radius: 5pt,
        clip: true,
        stroke: 0.8pt + rgb("#27272a"),
      )[
        #image(doc_cover_img, width: 100%)
      ]
    ]
    #v(1.0cm)
    #block(
      width: 100%,
      fill: zebra,
      inset: (x: 14pt, y: 12pt),
      radius: 4pt,
      stroke: (left: 3pt + highlight),
    )[
      #set text(size: 8.8pt, fill: ink)
      #grid(
        columns: (auto, 1fr),
        row-gutter: 5pt,
        column-gutter: 14pt,
        [*#lbl("Author", "Autore")*], [#doc_author],
        [*#lbl("Version", "Versione")*], [v#doc_version MKII],
        [*#lbl("Updated", "Aggiornato")*], [#doc_date],
        [*#lbl("Repository", "Repository")*], [https://github.com/fabriziosalmi/oldschoolbox],
        [*#lbl("License", "Licenza")*], [#lbl("MIT (open source)", "MIT (open source)")],
      )
    ]
  ]
]

// Table of contents
#page[
  #text(size: 15pt, weight: "bold", fill: accent)[#doc_toc_title]
  #v(3pt)
  #line(length: 100%, stroke: 1.1pt + accent)
  #v(8pt)
  #outline(title: none, depth: 2, indent: 1.2em)
]

// Main body
$body$
