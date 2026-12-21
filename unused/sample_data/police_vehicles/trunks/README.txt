Pasta trunks — APENAS porta-malas (nao aparece em reforco)

Cada arquivo = ID do modelo:
  490.ini  -> veiculo model 490
  416.ini  -> ambulancia
  442.ini  -> IML
  (helicoptero: use o ID do modelo, ex. 497.ini)

Formato do ini:
[seat]
position_x = 0.3
position_y = -2.6
position_z = 0.9

[trunk]
disabled = false
offset_x = 0
offset_y = -4
offset_z = 0

[seat]  = onde o ped fica preso no porta-malas
[trunk] offset = onde aparece a MARCACAO VERMELHA (checkpoint)
                relativo ao centro do veiculo (Y negativo = atras)

No jogo, menu customizar porta-malas:
  Assento X/Y/Z   = posicao do ped
  Marcacao X/Y/Z  = posicao da bolinha vermelha (preview ao vivo)

Ao fechar o menu, salva em data/police_vehicles/trunks/{id}.ini
