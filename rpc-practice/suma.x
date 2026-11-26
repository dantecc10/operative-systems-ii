struct entradas {
	int a;
	int b;
};

program CALCULADORA_PROG {
	version CALCULADORA_VER {
		int sumar(entradas) = 1;
		int RESTAR(entradas) = 2;
	} = 1;
} = 0x20000001;
