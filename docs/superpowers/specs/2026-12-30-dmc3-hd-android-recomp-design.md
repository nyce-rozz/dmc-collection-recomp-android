# Piloto: recompilação do DMC3 (HD Collection, PC) para Android ARM64

Data: 2026-12-30 · Status: rascunho para aprovação

## Intenção

Rodar o Devil May Cry 3 da **Devil May Cry HD Collection da Steam** nativamente em
Android ARM64, por **recompilação estática** do executável de PC. Sem emulação de
PS2 e sem Wine/Box64. Ninguém publicou ainda um recomp desta versão para Android.
O recomp que já existe (sindufha/Devil-may-cry-3-recomp) parte do DMC3 Special
Edition de 2006 (x86-32, D3D9) e tem o código fechado. O dono do projeto fornece a
própria cópia da Steam.

É um piloto de P&D. O sucesso é medido por marcos (abaixo), não por um port completo.

## Objetivos

1. Tirar a proteção da Steam (SteamStub) do `dmc3.exe` da cópia do usuário. Isso foi autorizado.
2. Fazer a tradução estática (lift) do `dmc3.exe` x86-64 para C/C++ e compilar para ARM64.
3. Criar uma camada de runtime que implemente as APIs do Windows que o jogo usa
   (Win32/kernel32, D3D11/DXGI, XInput, áudio, vídeo, Steam API) sobre Linux/Android.
4. Renderizar D3D11 → Vulkan com o **DXVK em build nativo**.
5. **Importar saves** de outras versões e de outros recomps, convertendo para o formato do
   DMC3 do HD Collection de PC:
   - PS2 (memory card: .ps2 / .psu / .max)
   - Xbox 360 e PS3 HD Collection (isso cobre também o recomp de macOS, que usa os dados do 360)
   - Switch (save tirado com homebrew, por exemplo JKSV)
   - PS4, só se o usuário já trouxer o save descriptografado (por exemplo com o Apollo)
   - PC Special Edition 2006 e o recomp de Android (sindufha), que usam o mesmo formato
   O importador detecta a origem sozinho e mostra o que vai ser importado antes de gravar.

## Não-objetivos

- DMC1 e DMC2 da coleção (o mesmo método serve depois, mas fica fora agora).
- Recursos online da Steam: conquistas e nuvem viram stubs que só registram em log.
- Desempenho final, suporte a vários GPUs ou loja.
- Vídeos (Media Foundation) nos marcos iniciais: podem ser pulados até o M4.

## Anti-objetivos (fracasso mesmo que "funcione")

- Ter emulador ou JIT x86 por baixo. Um alvo de salto indireto que não foi resolvido
  deve dar erro com log claro, e nunca cair num interpretador.
- Colocar no repositório ou no APK qualquer arquivo do jogo (exe, assets, saves). O
  usuário aponta para a própria pasta.
- Um import que corrompa o save atual. O importador sempre faz backup antes.

## Restrições

- O exe é x86-64, compilado com MSVC, e usa D3D11. Os recompiladores públicos que
  existem não cobrem essa combinação no Android.
- Licença: **GPL-3.0** para o projeto todo (aceita pelo dono), por causa da base pcrecomp/RisenRecomp.
- Aparelho alvo: **Poco X8 Pro** (Dimensity 8500 Ultra, GPU **Mali-G720 MC8**). O Turnip
  só serve para Adreno, então o DXVK roda sobre o driver Vulkan da Mali que vem no
  aparelho. Os recursos de Vulkan que o DXVK exige precisam ser checados no aparelho logo
  no começo (M0), com um APK pequeno de diagnóstico.
- Entrada: **controle físico** é o caminho principal. Os **botões na tela** são uma opção
  que se liga e desliga nas configurações e entram no M4.
- O container de desenvolvimento não tem GPU nem Android. Os testes de desktop usam
  Linux com Vulkan por software (lavapipe). ARM64 sem dispositivo se testa com
  aarch64 Linux via qemu-user. O teste real em Android depende do aparelho do usuário.
- Os arquivos do jogo chegam pelo usuário e nunca são commitados.

## Abordagens consideradas

| | Abordagem | Prós | Contras |
|---|---|---|---|
| **A (escolhida)** | Base pcrecomp/RisenRecomp + DXVK nativo para D3D11 | Único recompilador que já levou um jogo comercial x86-64 MSVC ao Android. A mesma pilha (pcrecomp + DXVK + Android) já faz o DMC3 SE de 2006 rodar | Projeto pequeno, GPL-3.0, nunca testado com D3D11 |
| B | Lifter do x64-mac-recomp + backend Android novo | Melhor lifter, com D3D11 e SEH validados | Todo o runtime é de macOS/Metal e teria que ser reescrito |
| C | aot-v4 | Já mira x64 → Android com D3D11 | Muito novo, D3D11 limitado, nenhum jogo comercial rodando |

Escolha: **A**. É o caminho com mais pedaços já provados no Android. Usamos o
x64-mac-recomp como **referência** (não como código) para os detalhes de D3D11,
SEH e convenções do MSVC x64. O usuário deixou a escolha técnica comigo.

## Marcos

- **M0 · Reconhecimento**: um APK de diagnóstico que lista os recursos de Vulkan da Mali-G720
  e testa o DXVK com um triângulo D3D11. Depois, identificar a build do exe (hash), tirar o SteamStub,
  listar as DLLs/funções importadas e confirmar a pilha real de áudio e vídeo
  (achamos que é FMOD + Media Foundation, falta confirmar). Achar o formato e o
  local do save do PC.
- **M1 · Janela no Linux x86-64**: lift completo, runtime mínimo e DXVK sobre
  lavapipe. O jogo abre a janela e chega ao primeiro frame renderizado (logo da Capcom).
- **M2 · Menu e entrada**: título e menu principal navegáveis com controle (XInput → SDL/evdev).
- **M3 · Missão 1 jogável no Linux**, com áudio.
- **M4 · Android ARM64**: APK que escolhe a pasta do jogo e chega ao mesmo ponto do
  M3 no aparelho do usuário. Os vídeos entram aqui (decodificados por FFmpeg ou
  MediaCodec, como o builder preferir).
- **M5 · Import de saves**: na ordem PS2 → PC SE / recomp de Android → 360/PS3 →
  Switch → PS4 (descriptografado). Cada formato ganha um teste com um save real
  que o usuário fornece.

## O que já está decidido

- Remover o SteamStub com o Steamless, numa cópia local. O original do usuário não é tocado.
- Steam API (`steam_api64.dll`): substituir por um stub local que responde "logado,
  offline", guarda o save em disco e registra as conquistas em log.
- O save nativo do nosso recomp usa o formato do HD Collection de PC. Assim, um save
  do PC da Steam funciona sem conversão.

## Decisões minhas (o dono pode revisar)

- **DLLs de terceiros (FMOD, se o M0 confirmar):** não traduzimos e não linkamos o
  FMOD oficial, por causa da licença e do conflito com a GPL. Reimplementamos só a
  parte da API que o jogo usa, sobre AAudio/SDL, do mesmo jeito que o recomp do SE
  de 2006 fez com o DirectSound. As outras DLLs seguem a mesma regra.
- **Ponto de desistência da A:** no fim do M1. Se o lift + DXVK não chegar ao
  primeiro frame, paramos, relatamos e reavaliamos a B. Enquanto o exe não chega,
  o runtime é desenvolvido contra um programa de teste D3D11 x64 feito por nós.
- **Saves de PS2:** aceitamos o DMC3 original e o Special Edition, de todas as
  regiões. Conteúdo que o original não tem (Vergil, Bloody Palace) fica bloqueado.
- **Save compartilhado:** se o save do HD Collection de PC também guarda dados do
  DMC1/2, o import preserva essas partes byte a byte.
- **Campos sem equivalente:** recebem o valor padrão, e a tela de prévia lista o que
  não pôde ser importado. O import nunca é recusado só por perda parcial.

## Fica com o builder

- Estrutura do repositório, sistema de build (CMake + NDK é o esperado) e testes.
- Como resolver os saltos indiretos (tabelas de switch, vtables), desde que respeite o anti-objetivo.
- Backend de áudio (AAudio/OpenSL no Android, SDL no Linux).
- Engenharia reversa dos formatos de save. Onde um formato for desconhecido, o M5
  daquele formato começa com uma pesquisa e só depois tem implementação.
