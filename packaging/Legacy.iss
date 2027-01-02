{ Frozen migration list. SHA-256 of BravoDeck.exe in the verified GitHub
  release ZIPs that predate per-install file stamps. Do not extend this list. }
function LegacyDigest(Version: String): String;
begin
  if Version = '0.1.0' then Result := 'c85631d05606ffa724cb72db993ff125b49e20402cb0f3461b73dd1629e9a5b6' else
  if Version = '0.2.0' then Result := 'b0b5b14cb1e804de77bbdd79ebb4b97f2519fa0758d95c3c53ac4daf1d427a89' else
  if Version = '0.2.1' then Result := '8c4562780f0273d8de37e4c76d362e02838b91337e49336d370e176439d64e4b' else
  if Version = '0.2.2' then Result := '4efc39e2b35cd71fa195f231ac4b565820431552cff3201beed10053cff76a05' else
  if Version = '0.3.0' then Result := '35e283cf412ed9bb462a7aa6b74b65d2636c6315764d4de2cfc17125616a356a' else
  if Version = '0.3.1' then Result := 'e03748cb8d4c8836f023d61d70d138f633d3e2ceca00c18061d1b6d8ffe73f5e' else
  if Version = '0.4.0' then Result := 'ab5271abb8ef4169ca5380ab30166e169550a07e771320a601121c91b3a9e81a' else
  if Version = '0.4.1' then Result := 'd533bb7fa4654a9ea211a60595e13ed0797d16c072c1f616cb9a3450aa8b5d8a' else
  if Version = '0.5.0' then Result := 'dc6dc60ea20fc03d30e8c11ff1743c53d6ad10d71d9682ea0d82534cd4108b7f' else
  if Version = '0.5.1' then Result := '6d154bcf2265ae0e97547f1b126eb37d53d4761ed334610dfb0c12c0be6175b9' else
  if Version = '0.6.0' then Result := '27f0bc416dd7e88bccec2ee72de78a40b219eb6f7871513aa0d333373df443b9' else
  if Version = '0.6.1' then Result := '6240aaa71df83538f77a401b7bdecaae080854e01a82eb3e9c26df4a3e6fd1c1' else
  if Version = '0.7.0' then Result := '2692ac07c5151a40475c565a54bae8171d7b0e25c8c965d3fda080a54cf3d870' else
  Result := '';
end;

function LegacyLicense(Hash: String): Boolean;
begin
  { Original MIT license, CRLF in published packages and LF in Git. }
  Result := (Hash = 'cbdc681305f6e06510dd7e272b6a906cdc0455ebd47ad502afbf66e9b6b75f86') or
            (Hash = 'cd4fc79ec73ea8746ef6421b9605c73c7680e85272b012e3847ecabab81afe42');
end;
