from pathlib import Path
p=Path(__file__).parent
s=(p.parent/'dependency_test.py').read_text()
s=s[:s.index('\ndef main():')]
s=s.replace("if re.fullmatch(r'r\\d+d',name):return name[:-1],32", "if re.fullmatch(r'r\\d+d',name):return name[:-1],32\n    if re.fullmatch(r'r\\d+b',name):return name[:-1],8")
(p/'scalar.py').write_text(s)
