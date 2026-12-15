# TargetEffect

**Português** | [English](README.en.md)

Anel no chão embaixo do alvo selecionado para **aCis 409** (Lineage II Interlude).

O `TargetEffect.dll` projeta um anel no chão embaixo do alvo que você seleciona: players, NPCs, monstros e o próprio personagem. O anel gira devagar, "respira" (cresce e volta) e acompanha o tamanho do alvo. A cor é escolhida no `TargetEffect.ini`, em RGB.

É só cliente:

| Parte | O que faz |
|---|---|
| **Cliente** (`client/TargetEffect.dll`) | Acompanha o alvo selecionado e projeta o anel embaixo dele. |

Não precisa mexer no servidor, no `interface.u` nem em nenhum `.dat` ou `.utx`: o anel fica dentro da DLL.

---

## Recursos

- **Projetado no chão:** o anel é um projector do próprio jogo, então se ajusta ao terreno, a rampas e a escadas, como as sombras.
- **Qualquer alvo:** players, NPCs, monstros e o próprio personagem (pode ser desligado com `Self=0`).
- **Tamanho pelo alvo:** o anel acompanha o raio de colisão de cada alvo (um boss grande ganha um anel grande), ou usa um raio fixo.
- **Cor em RGB** (`Color=255,207,0`), opacidade e imagem própria configuráveis.
- **Giro e "respiração"** com velocidade e intensidade configuráveis.
- **Configuração ao vivo:** o `TargetEffect.ini` é relido a cada segundo, então dá para trocar cor, tamanho e giro com o jogo aberto.
- O anel some ao desmarcar o alvo ou quando o alvo sai da sua visão.

---

## Como funciona

- O alvo vem do `UGameEngine::OnMyTargetSelected` (pacote `MyTargetSelected`), e o `UGameEngine::OnTargetUnselected` do próprio personagem limpa o alvo. A cada tick o pawn do alvo é buscado de novo pelo id (`UNetworkHandler::GetUser`): um alvo que saiu do cliente não tem pawn, e o anel some.
- Depois do `ULevel::Tick` do nível do alvo, a DLL cria um `Engine.DynamicProjector` (`ULevel::SpawnActor`) apontado para baixo e, a cada tick, move o projector para o alvo (`ULevel::FarMoveActor`), ajusta rotação e escala e o reanexa (`AProjector::Detach` / `Attach`), para ele ser desenhado onde o alvo está no mesmo frame. Sem alvo, o projector é destruído (`ULevel::DestroyActor`).
- A classe `DynamicProjector` é carregada sob demanda e presa na raiz (`AddToRoot`), senão o garbage collector a libera na troca de mapa.
- Os offsets das propriedades (`DrawScale`, `CollisionRadius`, `ProjTexture`) são achados pelo nome, pelas `UProperty` da engine, e conferidos com `Location` e `Rotation`. Se não baterem, a DLL se desliga sozinha.
- A textura do anel é criada pela DLL (`UTexture` RGBA8) a partir da imagem embutida ou de um PNG da pasta `system`, recolorida com a cor do ini.
- A DLL é carregada pelo `l2.exe` pela tabela de imports. Fora essa entrada de import no `l2.exe`, nenhum arquivo do jogo é alterado.

---

## Requisitos

- Cliente Interlude do aCis 409, com o `Engine.dll` / `Core.dll` comuns.
- Windows 10/11 (a DLL usa o Universal C Runtime, que também existe no Windows 7/8 atualizado).

---

## Instalação

1. Copie `client/TargetEffect.dll` e `client/TargetEffect.ini` para a pasta `system` do cliente.
2. Adicione a DLL na tabela de imports do `l2.exe`, para o jogo carregá-la ao abrir (precisa de Python 3 e `pip install pefile`):

   ```
   py -3 dll\tools\add_import.py "C:\caminho\do\cliente\system\l2.exe"
   ```

   - O script guarda uma cópia como `l2.exe.bak`.
   - Não muda nada se o import já existir.
   - Funciona também num `l2.exe` que já importa o `ArmorGlow.dll`, o `RankIcons.dll` e o `PlayerFace.dll`.
   - No `l2.exe` original, cuja última seção (`.rsrc`) é só leitura, o script cria uma seção nova (`.rimp`) para a tabela de imports.
   - Distribua o `l2.exe` alterado para os seus jogadores, junto com a DLL: sem ela, o jogo não abre.

Também dá para carregar o `TargetEffect.dll` com qualquer loader de DLL que o seu cliente já tenha. Nenhuma função precisa ser chamada; basta a DLL ser carregada.

---

## Configuração

### `system/TargetEffect.ini`

O jogo relê o arquivo a cada segundo.

| Chave | Significado |
|---|---|
| `Enabled` | `0` desliga o anel neste cliente. |
| `Color` | Cor do anel em RGB: `vermelho,verde,azul` (0 a 255 cada). Também aceita `#RRGGBB`. `original` usa as cores da imagem como estão. Padrão `255,207,0` (dourado). |
| `Opacity` | Opacidade do anel, de 0 a 100. |
| `Image` | PNG na pasta `system` (até 1024x1024) usado no lugar do anel embutido. Vazio = anel embutido. |
| `Size` | Tamanho em relação ao padrão (`1` = padrão). |
| `FixedRadius` | Maior que 0: usa esse raio para todos os alvos, em vez do raio de colisão de cada um. |
| `Pulse`, `PulsePeriod` | "Respiração": quanto o anel cresce no auge (em %) e quantos segundos leva cada respiração. `Pulse=0` desliga. |
| `RotationSpeed` | Giro em graus por segundo (negativo gira para o outro lado, `0` deixa parado). |
| `Self` | `1` = mostra o anel também quando o alvo é o próprio personagem. |
| `OffsetZ` | Sobe (ou desce, se negativo) o ponto de onde o anel é projetado. Normalmente `0`. |
| `Log` | `1` = grava `system/TargetEffect.log`. |

Exemplos de cor: `255,207,0` dourado, `255,40,40` vermelho, `60,160,255` azul, `80,255,120` verde.

---

## Trocando a imagem

O anel embutido fica em `dll/skin/target_ring.png` (512x512, com transparência). O centro da imagem fica no centro do alvo.

Para trocar sem compilar, coloque o PNG na pasta `system` e aponte a chave no ini (por exemplo `Image=MeuAnel.png`). A imagem é recolorida com `Color`: a cor de cada pixel vira a de `Color`, e o brilho e as partes brancas são mantidos. Para usar as cores da própria imagem, coloque `Color=original`.

Para trocar o padrão, substitua o PNG em `dll/skin/` e compile a DLL de novo. Se o anel da imagem não ocupar o mesmo espaço do original, ajuste o `Size`.

---

## Compilando a DLL

Precisa do [zig](https://ziglang.org) 0.16 ou mais novo (usado como compilador C para Windows 32 bits; a imagem é embutida com o `#embed` do C23).

```
cd dll
build.bat                                   (só compila o dll\TargetEffect.dll)
build.bat "C:\caminho\do\cliente\system"    (compila e copia a DLL para lá, e o ini se ainda não existir)
```

Se o `zig` não estiver no `PATH`, defina a variável `ZIG` com o caminho completo do `zig.exe`.

| Caminho | Conteúdo |
|---|---|
| `src/main.c` | Entrada, `TargetEffect.ini`, log, hooks, alvo, projector, textura. |
| `skin/` | Imagem embutida na DLL. |
| `tools/add_import.py` | Adiciona o `TargetEffect.dll` na tabela de imports do `l2.exe`. |
| `minhook/` | MinHook, usado nos hooks de funções. |

---

## Problemas comuns

Coloque `Log=1` no `TargetEffect.ini` e veja o `system/TargetEffect.log`:

| Linha no log | Significado |
|---|---|
| `hooks ready` | Todos os hooks estão no lugar. |
| `DynamicProjector class ...` | A classe do projector foi encontrada. |
| `offsets: ...` | Os offsets das propriedades foram achados. |
| `target N` / `target cleared` | Um alvo foi selecionado / desmarcado. |
| `texture ...` | A textura do anel foi feita (imagem, tamanho, cor e opacidade). |
| `projector spawned on target N` / `projector removed` | O anel foi criado / removido. |
| `export not found: ...` / `hook of ... failed` | O cliente tem outra versão do `Engine.dll` / `Core.dll`. |
| `unexpected property offsets: disabled` | Os offsets não bateram com os esperados: a DLL se desligou. |
| `class Engine.DynamicProjector not found` | A classe não foi encontrada no `Engine.u`: a DLL se desligou. |
| `SpawnActor(DynamicProjector) failed` | O jogo recusou criar o projector (é tentado de novo a cada 2 segundos). |
| `image not read: ...` | O arquivo da imagem não existe ou não é PNG/BMP; o anel embutido é usado. |
| `FAULT ...` | Um erro do jogo, com o módulo, os registradores e a pilha (só com `Log=1`). |

Se o anel não aparecer, confira:

- o `l2.exe` importa o `TargetEffect.dll`: com `Log=1`, o arquivo de log precisa existir;
- `Enabled=1`, `Opacity` maior que 0 e, para o próprio personagem, `Self=1`.

---

## Créditos

- [MinHook](https://github.com/TsudaKageyu/minhook), de Tsuda Kageyu (BSD 2-Clause, veja `dll/minhook/LICENSE.txt`). Alterado aqui para o `MH_EnableHook` percorrer só as threads do processo do jogo (`NtGetNextThread`), em vez de uma lista Toolhelp de todas as threads do sistema, que congelava o jogo por ~100 ms a cada hook.
- Veja também [ArmorGlow](https://github.com/felipeschustersc/ArmorGlow), [RankIcons](https://github.com/felipeschustersc/RankIcons) e [HUDPlayerFace](https://github.com/felipeschustersc/HUDPlayerFace).
