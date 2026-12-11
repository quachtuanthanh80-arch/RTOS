"""Tach ma nguon Phu luc A (A.2-A.8) trong BAO_CAO_MYI2C_v3.docx ra file.
Cach chay: python tools/extract_from_docx.py <duong_dan_docx> <thu_muc_ra>"""
import html, re, sys, zipfile
from pathlib import Path

def paragraphs(docx):
    xml = zipfile.ZipFile(docx).read('word/document.xml').decode('utf8')
    for p in re.findall(r'<w:p[ >].*?</w:p>', xml, flags=re.S):
        out = []
        for tok in re.findall(r'<w:t(?: [^>]*)?>(.*?)</w:t>|<w:tab/>|<w:br/>', p, flags=re.S):
            out.append(tok)
        # re.findall tra '' cho w:tab / w:br -> xu ly rieng
        text = ''
        for m in re.finditer(r'<w:t(?: [^>]*)?>(.*?)</w:t>|(<w:tab/>)|(<w:br/>)', p, flags=re.S):
            if m.group(1) is not None:
                text += m.group(1)
            elif m.group(2):
                text += '\t'
            else:
                text += '\n'
        yield html.unescape(text)

SECTIONS = {
    'A.5.': 'Core/Inc/myI2C_demo.h',
    'A.6.': 'Core/Src/myI2C_demo.c',
    'A.7.': 'Core/Inc/myI2C_rtos_demo.h',
    'A.8.': 'Core/Src/myI2C_rtos_demo.c',
    'A.2.': 'Core/Src/stm32g0xx_it_user_code.c.txt',
    'A.3.': 'Core/Src/stm32g0xx_hal_msp_user_code.c.txt',
    'A.4.': 'Core/Src/main_user_code.c.txt',
}

def main(docx, outdir):
    paras = list(paragraphs(docx))
    start = max(i for i, t in enumerate(paras) if t.startswith('Phụ lục A'))
    cur, files = None, {}
    for t in paras[start:]:
        key = next((k for k in SECTIONS if t.startswith(k)), None)
        if key or re.match(r'^A\.\d+\.', t):
            cur = SECTIONS.get(key)
            if cur:
                files[cur] = []
            continue
        if cur:
            files[cur].append(t)
    for rel, lines in files.items():
        p = Path(outdir) / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text('\n'.join(lines).rstrip() + '\n', encoding='utf8', newline='\n')
        print(f'{rel}: {len(lines)} dong')

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
