#pragma once
// Injeção do painel "Osmium Video Options" na view hbui via cohtml.
// Símbolos resolvidos por nome mangled (exportados em libminecraftpe.so 26.71), sem offsets.
namespace osmium::inject {
// Instala o hook de cohtml::ViewImpl::LoadURL. Retorna false se qualquer símbolo ou hook falhar.
bool install(void* pl_hook_fn);
void remove();
}
