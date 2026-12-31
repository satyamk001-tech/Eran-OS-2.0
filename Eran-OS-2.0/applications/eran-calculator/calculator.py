#!/usr/bin/python3
"""Eran Calculator — Standard & scientific calculator for Eran OS 2.0."""
import ast
import math
import operator
import sys
from pathlib import Path
from PyQt5.QtCore import Qt
from PyQt5.QtGui import QIcon
from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget, QVBoxLayout, QGridLayout,
    QLineEdit, QPushButton, QLabel
)

STYLE = """
QMainWindow, QWidget { background: #141728; color: #f5f6ff; font-family: "Inter", "DejaVu Sans"; }
QLabel#hist { color: #9ea6c9; font-size: 13px; padding: 2px 6px; }
QLineEdit { background: #1d2238; border: 1px solid #353d60; border-radius: 12px; padding: 12px; font-size: 26px; font-weight: 700; color: #ffffff; }
QPushButton { background: #262c47; border: 0; border-radius: 10px; font-size: 16px; font-weight: 600; color: #ffffff; min-height: 46px; }
QPushButton:hover { background: #343c60; }
QPushButton#op { background: #32395b; color: #9fc5ff; }
QPushButton#eq { background: #da542a; color: #ffffff; }
QPushButton#eq:hover { background: #eb6338; }
QPushButton#clear { background: #4a2a39; color: #ff9eb0; }
"""

BIN_OPS = {
    ast.Add: operator.add,
    ast.Sub: operator.sub,
    ast.Mult: operator.mul,
    ast.Div: operator.truediv,
    ast.Mod: operator.mod,
    ast.Pow: operator.pow,
}
UNARY_OPS = {ast.UAdd: operator.pos, ast.USub: operator.neg}
FUNCS = {
    'sqrt': math.sqrt,
    'sin': lambda x: math.sin(math.radians(x)),
    'cos': lambda x: math.cos(math.radians(x)),
    'tan': lambda x: math.tan(math.radians(x)),
    'log': math.log10,
    'ln': math.log,
    'abs': abs,
}
CONSTS = {'pi': math.pi, 'e': math.e}


def safe_eval(expr):
    """Safely evaluate arithmetic and scientific math expressions via AST."""
    expr = expr.replace('^', '**').replace('×', '*').replace('÷', '/').strip()
    if not expr:
        return 0
    tree = ast.parse(expr, mode='eval')

    def _eval(node):
        if isinstance(node, ast.Expression):
            return _eval(node.body)
        if isinstance(node, ast.Constant) and isinstance(node.value, (int, float)):
            return node.value
        if isinstance(node, ast.Name) and node.id in CONSTS:
            return CONSTS[node.id]
        if isinstance(node, ast.BinOp) and type(node.op) in BIN_OPS:
            return BIN_OPS[type(node.op)](_eval(node.left), _eval(node.right))
        if isinstance(node, ast.UnaryOp) and type(node.op) in UNARY_OPS:
            return UNARY_OPS[type(node.op)](_eval(node.operand))
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id in FUNCS and len(node.args) == 1 and not node.keywords:
            return FUNCS[node.func.id](_eval(node.args[0]))
        raise ValueError('Unsupported expression')

    res = _eval(tree)
    if isinstance(res, float) and res.is_integer():
        return int(res)
    return round(res, 12) if isinstance(res, float) else res


class Calculator(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle('Eran Calculator')
        self.resize(360, 480)
        icon_path = Path('/usr/share/eran/assets/calc.svg')
        if not icon_path.exists():
            icon_path = Path(__file__).resolve().parents[2] / 'desktop/assets/calc.svg'
        if icon_path.exists():
            self.setWindowIcon(QIcon(str(icon_path)))
        self.setStyleSheet(STYLE)

        central = QWidget()
        self.setCentralWidget(central)
        root = QVBoxLayout(central)
        root.setContentsMargins(14, 14, 14, 14)
        root.setSpacing(10)

        self.history = QLabel('')
        self.history.setObjectName('hist')
        self.history.setAlignment(Qt.AlignRight)
        root.addWidget(self.history)

        self.display = QLineEdit()
        self.display.setAlignment(Qt.AlignRight)
        self.display.setPlaceholderText('0')
        self.display.returnPressed.connect(self.evaluate)
        root.addWidget(self.display)

        grid = QGridLayout()
        grid.setSpacing(8)
        rows = [
            [('C', 'clear'), ('⌫', 'op'), ('(', 'op'), (')', 'op')],
            [('sqrt(', 'op'), ('sin(', 'op'), ('cos(', 'op'), ('÷', 'op')],
            [('7', ''), ('8', ''), ('9', ''), ('×', 'op')],
            [('4', ''), ('5', ''), ('6', ''), ('-', 'op')],
            [('1', ''), ('2', ''), ('3', ''), ('+', 'op')],
            [('0', ''), ('.', ''), ('^', 'op'), ('=', 'eq')],
        ]
        for r, row in enumerate(rows):
            for c, (label, role) in enumerate(row):
                b = QPushButton(label)
                if role:
                    b.setObjectName(role)
                b.clicked.connect(lambda _=False, tok=label: self.press(tok))
                grid.addWidget(b, r, c)
        root.addLayout(grid, 1)

    def press(self, tok):
        if tok == 'C':
            self.display.clear()
            self.history.clear()
        elif tok == '⌫':
            self.display.backspace()
        elif tok == '=':
            self.evaluate()
        else:
            self.display.insert(tok)

    def evaluate(self):
        expr = self.display.text().strip()
        if not expr:
            return
        try:
            res = safe_eval(expr)
            self.history.setText(f'{expr} =')
            self.display.setText(str(res))
        except Exception:
            self.history.setText('Invalid expression')


if __name__ == '__main__':
    app = QApplication(sys.argv)
    app.setStyle('Fusion')
    win = Calculator()
    win.show()
    sys.exit(app.exec_())
