# Teste do celular (M0): DMC3 Diagnóstico v0.1

Este app **não roda o jogo**. Ele responde uma pergunta só: o driver de vídeo do seu
Poco X8 Pro (GPU Mali-G720) tem o que o DXVK precisa para traduzir o Direct3D 11 do
DMC3 para Vulkan? Ele não usa nenhum arquivo do jogo e não pede nenhuma permissão.

## Como instalar

1. Copie `DMC3-Diagnostico-arm64-v0.1.apk` para o celular.
2. Abra o arquivo pelo app Arquivos. Se o Android pedir, permita "instalar apps desconhecidos"
   para o app Arquivos (o HyperOS pode mostrar um aviso de segurança: é esperado, porque o app
   não vem da Play Store).
3. Abra **DMC3 Diagnóstico**.

## O que você vai ver

- Por uns 2 segundos, um **triângulo vermelho** num fundo preto (se o driver suportar).
- Depois, uma tela de texto:
  - **Verde, "DXVK OK"**: o DXVK funcionou no seu celular.
  - **Vermelho, "DXVK NAO SUPORTADO"**: com a lista do que falta (linhas "falta: ...").
  - **Vermelho, "DXVK FALHOU"**: o driver tinha tudo, mas algo deu errado ao desenhar.
- **Toque na tela** para compartilhar o relatório (por exemplo, mandando para você mesmo no
  WhatsApp/Telegram/e-mail) e cole aqui no chat.

## O que me mandar de volta

1. O texto do relatório (o compartilhamento).
2. Um print da tela de resultado.
3. Os arquivos que o app grava em `Android/data/io.github.dmc3hdrecomp.diag/files/`
   (abra pelo app Arquivos; alguns HyperOS só mostram essa pasta conectando no PC):
   - `relatorio.json`: o relatório completo. Se o app fechar no meio, ele fica com
     `"tri_result":"PENDING"`, mas a lista de recursos do driver já está lá.
   - `*_d3d11.log` e `*_dxgi.log`: o log do próprio DXVK.
4. Se o app fechar sozinho antes da tela de texto: me diga em que momento fechou
   (antes ou depois do triângulo). Se você tiver o `adb` no PC, rode
   `adb logcat -d | grep -iE "dmc3diag|dxvk|SDL|vulkan|DEBUG"` e me mande a saída.

## O que cada resultado significa para o projeto

- **DXVK OK** → seguimos o plano como está (próximo passo: lift do `dmc3.exe`).
- **Falta algum recurso** → paramos e discutimos antes do M1. Os candidatos conhecidos na
  Mali são `geometryShader`, `transformFeedback`/`geometryStreams` e `textureCompressionBC`,
  todos exigidos pelo D3D11 do DXVK 2.6.2. Há caminhos (emular no DXVK, outro tradutor),
  mas mudam o tamanho do trabalho.
- **Fechou/falhou** → o log diz se é driver, janela ou DXVK.
